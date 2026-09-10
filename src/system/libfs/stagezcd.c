#include "mgs_type.h"
#include "stage_cipher.h"

#include "libfs.h"
#include "native_thread.h"
#include "pc_startup.h"
#include "../../game/stage_image.h"
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PS2_EE
#include "../../sdk/zlib/zlib.h"
#include "libgv.h"
#include "pc_memory.h"
#include "libsnd.h"
#include "libdg.h"
#undef PS2_EE

/* inflate writes its whole state into ctx->zlib_buf, so a reserve that is one
   byte short corrupts whatever the struct declares next instead of failing. */
typedef char stg_zlib_buf_check[
	sizeof( ( ( STG_DECODER * )0 )->zlib_buf ) >= ZLIB_INFLATE_WORK_SIZE ? 1 : -1 ] ;

#define STG_READ_ERROR 0x00010000U

STG_DECODER	*STG_ActiveDecoder ;

static STG_LOAD_INFO *active_load ;
static STG_STAGE_DATA stage_data ;
static int load_error ;
static int index_error ;
static u_int index_capacity ;

typedef struct _STG_LOAD_ALLOCATION {
	struct _STG_LOAD_ALLOCATION *next ;
	void *data ;
	int published ;
} STG_LOAD_ALLOCATION ;

int STG_GetLoadError( void )
{
	return load_error ;
}

char const *STG_LoadErrorString( int error )
{
	switch( error ){
	case STG_ERROR_MEMORY: return "Stage load ran out of memory." ;
	case STG_ERROR_STAGE: return "Requested stage was not found." ;
	case STG_ERROR_THREAD: return "Unable to start the stage decoder." ;
	case STG_ERROR_READ: return "Unable to read stage data." ;
	case STG_ERROR_DECODE: return "Stage data decompression failed." ;
	case STG_ERROR_FORMAT: return "Stage data has an invalid format." ;
	case STG_ERROR_RESOURCE: return "A stage resource could not be initialized." ;
	case STG_ERROR_CANCELLED: return "Stage loading was cancelled." ;
	case STG_ERROR_BUSY: return "A stage load is already active." ;
	default: return "Stage loading failed." ;
	}
}

static void decoder_fail( STG_DECODER *ctx, int error )
{
	GS_NativeLock() ;
	if( ctx->error == 0 ) ctx->error = error ;
	ctx->stop_requested = 1 ;
	GS_NativeUnlock() ;
}

static int decoder_stopping( STG_DECODER *ctx )
{
	int stop ;
	GS_NativeLock() ;
	stop = ctx->stop_requested ;
	GS_NativeUnlock() ;
	return stop ;
}

static void *load_alloc( STG_LOAD_INFO *info, u_int size, u_int heap, u_int align )
{
	STG_LOAD_ALLOCATION *allocation ;
	void *data ;

	if( size > INT_MAX - 256 ){
		info->error = STG_ERROR_MEMORY ;
		return NULL ;
	}
	allocation = malloc( sizeof( *allocation ) ) ;
	if( allocation == NULL ){
		info->error = STG_ERROR_MEMORY ;
		return NULL ;
	}
	data = MEM_Alloc( size, heap, align ) ;
	if( data == NULL ){
		free( allocation ) ;
		info->error = STG_ERROR_MEMORY ;
		return NULL ;
	}
	allocation->data = data ;
	allocation->published = 0 ;
	allocation->next = info->allocations ;
	info->allocations = allocation ;
	return data ;
}

static void publish_allocation( STG_LOAD_INFO *info, void *data )
{
	STG_LOAD_ALLOCATION *allocation ;
	for( allocation = info->allocations ; allocation != NULL ; allocation = allocation->next ){
		if( allocation->data == data ) allocation->published = 1 ;
	}
}

STG_STAGE_DATA const *STG_GetStageData( void )
{
	return &stage_data ;
}

u_int		STG_CipherKey ;
u_int		STG_CipherStep ;

STG_INDEX	STG_StageIndex[ 2 ] ;

#define STG_NOINLINE __attribute__((noinline))

void STG_NOINLINE STG_CipherSeed( u_short *key )
{
	u_int	s ;

	s = *key ^ 0x9385 ;
	STG_CipherKey = s | ( ( s ^ 0x6576 ) << 16 ) ;
	STG_CipherStep = s * 278 ;
}

void STG_NOINLINE STG_CipherXor( void *buf, int size )
{
	u_int	*p ;
	u_int	step ;

	p = ( u_int * )buf ;
	step = STG_CipherStep ;

	for( ; size > 0 ; size -= 4 ){
		*p = *p ^ STG_CipherKey ;
		p++ ;
		STG_CipherKey = STG_CipherKey * 48828125 + step ;
	}
}

#undef STG_NOINLINE

void STG_SignalReadDone( void )
{
	GS_NativeSignalSema( STG_ActiveDecoder->read_sem ) ;
}

static void signal_read_done( GMD_READ_STATUS *read )
{
	( void )read ;
	STG_SignalReadDone() ;
}

int STG_ReadSectorsAsync( void *dst, int lsn, int size )
{
	while( GMD_GetStat() != 0 ){
		if( ( GMD_GetStat() & STG_READ_ERROR ) != 0 ) return 0 ;
		if( decoder_stopping( STG_ActiveDecoder ) ) return 0 ;
	}
	InvalidDCache( dst, ( char * )dst + size ) ;
	GMD_SendCmd1( dst, lsn, size, signal_read_done, -1 ) ;
	return ( GMD_GetStat() & STG_READ_ERROR ) == 0 ;
}

void STG_InflateWorker( STG_DECODER *ctx )
{
	STG_READ_STATUS	*rs ;
	z_stream		z = { 0 } ;
	int				read, rest ;
	int				first ;
	int				status ;
	int				prefetched ;
	int				ended = 0 ;

	rs = &ctx->read_status ;
	rs->intr_size = -1 ;

	ctx->which = 0 ;
	rest = rs->total_size ;
	first = 1 ;
	if( rest <= 0 || ctx->org_size <= 0 ){
		decoder_fail( ctx, STG_ERROR_FORMAT ) ;
		return ;
	}

	read = ( rest > STG_DEC_READBUFFER ) ? STG_DEC_READBUFFER : rest ;
	if( !STG_ReadSectorsAsync( ctx->read_buffer[ ctx->which ], rs->pos, read ) ){
		if( !decoder_stopping( ctx ) ) decoder_fail( ctx, STG_ERROR_READ ) ;
		return ;
	}
	rs->pos += FS_SECTOR_ALIGN( read ) / FS_SECTOR_SIZE ;

	z.buffer = ctx->zlib_buf ;
	if( inflateInit_( &z, "1.1.3", sizeof( z_stream ) ) != Z_OK ){
		GS_NativeWaitSema( ctx->read_sem ) ;
		decoder_fail( ctx, STG_ERROR_DECODE ) ;
		return ;
	}
	z.next_out = rs->buffer ;
	z.avail_out = ctx->org_size ;

	while( rs->read_size < rs->total_size ){
		if( GS_NativeWaitSema( ctx->read_sem ) < 0 ){
			decoder_fail( ctx, STG_ERROR_READ ) ;
			break ;
		}
		if( decoder_stopping( ctx ) ) break ;

		rest -= read ;
		rs->read_size += read ;

		z.next_in = ctx->read_buffer[ ctx->which ] ;
		z.avail_in = read ;
		if( first ){
			first = 0 ;
			STG_CipherSeed( ( u_short * )z.next_in ) ;
			STG_CipherXor( z.next_in, read ) ;
			*( u_short * )z.next_in += ( 0x9C78 - 0x9385 ) ;
		}else{
			STG_CipherXor( z.next_in, read ) ;
		}

		prefetched = 0 ;
		if( rest > 0 ){
			ctx->which = 1 - ctx->which ;
			read = ( rest > STG_DEC_READBUFFER ) ? STG_DEC_READBUFFER : rest ;
			if( !STG_ReadSectorsAsync( ctx->read_buffer[ ctx->which ], rs->pos, read ) ){
				decoder_fail( ctx, STG_ERROR_READ ) ;
				break ;
			}
			prefetched = 1 ;
			rs->pos += FS_SECTOR_ALIGN( read ) / FS_SECTOR_SIZE ;
		}

		for( ;; ){
			u_int input_before = z.avail_in ;
			u_int output_before = z.avail_out ;
			status = inflate( &z, Z_NO_FLUSH ) ;
			GS_NativeLock() ;
			ctx->decoded_size = ctx->org_size - z.avail_out ;
			GS_NativeUnlock() ;
			if( status == Z_STREAM_END ){
				ended = 1 ;
				break ;
			}
			if( status != Z_OK || ( input_before == z.avail_in && output_before == z.avail_out ) ){
				decoder_fail( ctx, STG_ERROR_DECODE ) ;
				break ;
			}
			if( z.avail_in == 0 ) break ;
			if( decoder_stopping( ctx ) ) break ;
		}
		if( decoder_stopping( ctx ) ){
			if( prefetched ) GS_NativeWaitSema( ctx->read_sem ) ;
			break ;
		}
	}
	if( !decoder_stopping( ctx ) && ( !ended || z.avail_out != 0 ) ){
		decoder_fail( ctx, STG_ERROR_DECODE ) ;
	}
	inflateEnd( &z ) ;
}

void STG_RawWorker( STG_DECODER *ctx )
{
	STG_READ_STATUS	*rs ;
	int				size ;

	rs = &ctx->read_status ;

	size = rs->total_size - rs->read_size ;
	if( rs->intr_size > 0 && rs->intr_size < size ){
		size = rs->intr_size ;
	}

	if( size <= 0 || !STG_ReadSectorsAsync( rs->buffer, rs->pos, size ) ||
		GS_NativeWaitSema( ctx->read_sem ) < 0 ){
		if( !decoder_stopping( ctx ) ) decoder_fail( ctx, STG_ERROR_READ ) ;
		return ;
	}

	GS_NativeLock() ;
	rs->read_size += size ;
	rs->buffer = ( char * )rs->buffer + size ;
	rs->pos += FS_SECTOR_ALIGN( size ) / FS_SECTOR_SIZE ;
	GS_NativeUnlock() ;
}

u_int STG_GetProgress( void )
{
	STG_DECODER	*ctx ;

	ctx = STG_ActiveDecoder ;

	if( ctx->command == STG_DEC_COMPRESSED_READ ){
		return ctx->decoded_size ;
	}
	if( ctx->command == STG_DEC_NORMAL_READ ){
		return ctx->read_status.read_size ;
	}
	return ctx->read_status.read_size ;
}

void STG_DecoderThread( STG_DECODER *ctx )
{
	for( ;; ){
		if( GS_NativeWaitSema( ctx->sem ) < 0 ){
			decoder_fail( ctx, STG_ERROR_THREAD ) ;
			break ;
		}

		while( !decoder_stopping( ctx ) ){
			int command ;
			GS_NativeLock() ;
			command = ctx->command ;
			GS_NativeUnlock() ;
			if( command == STG_DEC_IDLE ) break ;
			switch( command ){
			  case STG_DEC_COMPRESSED_READ :
				STG_InflateWorker( ctx ) ;
				break ;
			  case STG_DEC_NORMAL_READ :
				STG_RawWorker( ctx ) ;
				break ;
			  case STG_DEC_END :
				STG_RequestStop( ctx ) ;
				break ;
			  default:
				decoder_fail( ctx, STG_ERROR_FORMAT ) ;
				break ;
			}
			GS_NativeLock() ;
			if( ctx->stop_requested ){
				GS_NativeUnlock() ;
				break ;
			}
			if( ctx->callback != NULL ){
				( *ctx->callback )( &ctx->read_status ) ;
			}
			if( ctx->read_status.read_size == ctx->read_status.total_size ){
				ctx->command = STG_DEC_IDLE ;
				GS_NativeUnlock() ;
				break ;
			}
			GS_NativeUnlock() ;
		}
		if( decoder_stopping( ctx ) ) break ;
	}
	GS_NativeLock() ;
	ctx->finished = 1 ;
	GS_NativeSignalSema( ctx->finished_sem ) ;
	GS_NativeUnlock() ;
}

void STG_RequestCompressed( void *dest, int pos, u_int size, u_int orgSize, GMD_READ_CALLBACK callback, u_int intrSize )
{
	STG_DECODER	*ctx ;

	ctx = STG_ActiveDecoder ;
	GS_NativeLock() ;

	if( pos > 0 ){
		ctx->read_status.pos = pos ;
	}
	ctx->read_status.buffer = dest ;
	ctx->read_status.intr_size = intrSize ;
	ctx->read_status.total_size = size ;
	ctx->read_status.read_size = 0 ;
	ctx->org_size = orgSize ;
	ctx->callback = callback ;
	ctx->command = STG_DEC_COMPRESSED_READ ;
	ctx->decoded_size = 0 ;

	GS_NativeSignalSema( ctx->sem ) ;
	GS_NativeUnlock() ;
}

void STG_RequestRaw( void *dest, int pos, u_int size, GMD_READ_CALLBACK callback, u_int intrSize )
{
	STG_DECODER	*ctx ;

	ctx = STG_ActiveDecoder ;
	GS_NativeLock() ;

	if( pos > 0 ){
		ctx->read_status.pos = pos ;
	}
	ctx->read_status.buffer = dest ;
	ctx->read_status.intr_size = intrSize ;
	ctx->read_status.total_size = size ;
	ctx->read_status.read_size = 0 ;
	ctx->callback = callback ;
	ctx->command = STG_DEC_NORMAL_READ ;

	GS_NativeSignalSema( ctx->sem ) ;
	GS_NativeUnlock() ;
}

static void decoder_thread( void *context )
{
	STG_DecoderThread( context ) ;
}

int STG_CreateDecoderThread( STG_DECODER *ctx )
{
	ctx->which = 0 ;
	STG_ActiveDecoder = ctx ;

	ctx->thread_started = GS_NativeStartThread( "STGDEC", decoder_thread, ctx ) >= 0 ;
	return ctx->thread_started ;
}

void STG_RequestStop( STG_DECODER *ctx )
{
	GS_NativeLock() ;
	ctx->stop_requested = 1 ;
	if( ctx->sem != NULL ) GS_NativeSignalSema( ctx->sem ) ;
	GS_NativeUnlock() ;
}

void STG_HeaderReadCallback( STG_READ_STATUS *rs )
{
	STG_INDEX	*index ;

	if( rs->read_size == FS_SECTOR_SIZE ){
		index = &STG_StageIndex[ FS_CurrentLayer ] ;

		memcpy( &index->header, ( char * )rs->buffer - FS_SECTOR_SIZE, sizeof( STG_INDEX_HEADER ) ) ;

		STG_CipherKey = index->header.seed ;
		STG_CipherStep = STG_CipherKey ^ 0xf0f0 ;
		STG_CipherXor( ( char * )&index->header + 4, sizeof( STG_INDEX_HEADER ) - 4 ) ;

		if( index->header.version != 1 || index->header.sector <= 0 || index->header.stagenum <= 0 ||
			( u_int )index->header.sector * FS_SECTOR_SIZE > index_capacity ||
			sizeof( STG_INDEX_HEADER ) + index->header.stagenum * sizeof( STG_ENTRY ) >
			( u_int )index->header.sector * FS_SECTOR_SIZE ){
			index_error = STG_ERROR_FORMAT ;
			rs->total_size = rs->read_size ;
		}else{
			rs->total_size = index->header.sector * FS_SECTOR_SIZE ;
		}
	}
}

void STG_LoadIndex( int alt )
{
	void		*buffer = NULL ;
	u_int		maxsize ;
	int			pos ;
	short		stagenum ;
	STG_ENTRY	*src ;
	STG_ENTRY	*entries = NULL ;
	int			i ;

	maxsize = MEM_GetLargestFreeSize( 2 ) ;
	index_error = 0 ;
	index_capacity = maxsize ;
	if( maxsize < FS_SECTOR_SIZE || maxsize > INT_MAX ){
		index_error = STG_ERROR_MEMORY ;
		goto failed ;
	}
	buffer = MEM_Alloc( maxsize, 2, 0x10 ) ;
	if( buffer == NULL ){
		index_error = STG_ERROR_MEMORY ;
		goto failed ;
	}

	if( alt ){
		pos = FS_GET_FILE_ALT_POS( FS_FILE_STAGE ) ;
		FS_CurrentLayer = FS_GET_FILE_ALT_LAYER( FS_FILE_STAGE ) ;
	}else{
		pos = FS_GET_FILE_POS( FS_FILE_STAGE ) ;
		FS_CurrentLayer = FS_FileTable[ FS_FILE_STAGE ].layer ;
	}
	if( pos <= 0 || FS_CurrentLayer < 0 || FS_CurrentLayer > 1 ){
		index_error = STG_ERROR_STAGE ;
		goto failed ;
	}

	DBG_Printf( "reading sector buffer = %X size = %X\n", buffer, maxsize ) ;

	while( GMD_GetStat() != 0 ){
		if( ( GMD_GetStat() & STG_READ_ERROR ) != 0 ){
			index_error = STG_ERROR_READ ;
			goto failed ;
		}
	}
	InvalidDCache( buffer, ( char * )buffer + maxsize ) ;
	/* The read runs to completion inside the call, callbacks and all, so the
	   index is ready here; the PS2 build parked the thread until an interrupt. */
	GMD_SendCmd1( buffer, pos, maxsize, STG_HeaderReadCallback, FS_SECTOR_SIZE ) ;
	if( ( GMD_GetStat() & STG_READ_ERROR ) != 0 ){
		index_error = STG_ERROR_READ ;
		goto failed ;
	}
	if( index_error != 0 ) goto failed ;

	DBG_Printf( "read end\n" ) ;

	stagenum = STG_StageIndex[ FS_CurrentLayer ].header.stagenum ;
	src = ( STG_ENTRY * )( ( char * )buffer + sizeof( STG_INDEX_HEADER ) ) ;
	entries = ( STG_ENTRY * )MEM_Alloc( stagenum * sizeof( STG_ENTRY ), 0, 0x10 ) ;
	if( entries == NULL ){
		index_error = STG_ERROR_MEMORY ;
		goto failed ;
	}
	STG_CipherXor( src, stagenum * sizeof( STG_ENTRY ) ) ;

	for( i = 0 ; i < stagenum ; i++ ){
		if( memchr( src[ i ].name, '\0', sizeof( src[ i ].name ) ) == NULL ||
			src[ i ].offset <= 0 || src[ i ].offset > INT_MAX - pos ){
			index_error = STG_ERROR_FORMAT ;
			goto failed ;
		}
		memcpy( entries[ i ].name, src[ i ].name, sizeof( entries[ i ].name ) ) ;
		entries[ i ].offset = src[ i ].offset + pos ;
		DBG_Printf( "%08X %s\n", entries[ i ].offset, entries[ i ].name ) ;
	}

	STG_StageIndex[ FS_CurrentLayer ].entries = entries ;
	MEM_Free( buffer ) ;
	return ;

failed:
	if( entries != NULL ) MEM_Free( entries ) ;
	if( buffer != NULL ) MEM_Free( buffer ) ;
	load_error = index_error ;
	GS_StartupFailGame( STG_LoadErrorString( index_error ) ) ;
	GS_StartupExitGame() ;
}

#define GV_INIT_NOCACHE		0
#define GV_INIT_CACHE		1
#define GV_INIT_RESIDENT	2

int STG_FindEntry( char const *name )
{
	int			i;
	STG_INDEX	*idx;

	if( name == NULL || strlen( name ) >= sizeof( STG_StageIndex[ 0 ].entries[ 0 ].name ) ) return -1;
	if( FS_CurrentLayer < 0 || FS_CurrentLayer > 1 ) return -1;
	idx = &STG_StageIndex[ FS_CurrentLayer ];
	for( i = 0; idx->entries != NULL && i < idx->header.stagenum; i++ ){
		if( strncmp( idx->entries[ i ].name, name, sizeof( idx->entries[ i ].name ) ) == 0 ){
			return idx->entries[ i ].offset;
		}
	}

	idx = &STG_StageIndex[ 1 - FS_CurrentLayer ];
	if( idx->entries == NULL ) return -1;
	for( i = 0; i < idx->header.stagenum; i++ ){
		if( strncmp( idx->entries[ i ].name, name, sizeof( idx->entries[ i ].name ) ) == 0 ){
			FS_CurrentLayer = 1 - FS_CurrentLayer;
			return idx->entries[ i ].offset;
		}
	}
	return -1;
}

u_int STG_IsControlTag( int tag )
{
	if( tag > STG_ID_SECTION_END ){
		if( tag <= STG_ID_RESIDENT || tag == STG_ID_BINARY ){
			return 1;
		}
	}
	return 0;
}

u_int STG_ClassifyTag( int tag )
{
	switch( tag ){
	  case STG_ID_NOCACHE:
		return GV_INIT_NOCACHE;
	  case STG_ID_CACHE:
		return GV_INIT_CACHE;
	  case STG_ID_RESIDENT:
		return GV_INIT_RESIDENT;
	}
	return GV_INIT_NOCACHE;
}

static int validate_directory( STG_LOAD_INFO *info )
{
	STG_TAG const *tags = info->datacnf->tags;
	int i, sections = 0, resources = 0, binaries = 0;
	long64 position = FS_SECTOR_ALIGN( info->cnf_size );

	if( info->tagnum < 2 || !STG_IS_END_TAG( tags[ info->tagnum - 1 ].id ) ) return 0;
	for( i = 0; i < info->tagnum - 1; i++ ){
		int j, entries = 0;
		if( STG_IS_SECTION_END( tags[ i ].id ) ) continue;
		if( !STG_IS_SECTION_TAG( tags[ i ].id ) || tags[ i ].offset <= 0 ) return 0;
		if( i + 1 >= info->tagnum - 1 ) return 0;
		if( tags[ i ].id == STG_ID_BINARY ){
			if( binaries++ != 0 || ( i != 0 && !( i == 1 && STG_IS_SECTION_END( tags[ 0 ].id ) ) ) ||
				!STG_IS_COMPRESSED_TAG( tags[ i + 1 ].id ) ||
				( u_int )tags[ i ].offset > GS_NativeStageOverlayCapacity() ) return 0;
		}
		if( STG_IS_COMPRESSED_TAG( tags[ i + 1 ].id ) &&
			( STG_COMPRESSED_SIZE( tags[ i + 1 ].id ) == 0 || tags[ i + 1 ].offset < 0 ) ) return 0;
		if( STG_IsControlTag( tags[ i ].id ) ){
			sections++;
			resources += tags[ i ].id != STG_ID_BINARY;
			position += STG_IS_COMPRESSED_TAG( tags[ i + 1 ].id ) ?
				FS_SECTOR_ALIGN( STG_COMPRESSED_SIZE( tags[ i + 1 ].id ) ) :
				FS_SECTOR_ALIGN( ( long64 )tags[ i ].offset );
			if( position > INT_MAX ) return 0;
		}
		for( j = i + 1; j < info->tagnum - 1 && !STG_IS_SECTION_END( tags[ j ].id ); j++ ){
			if( STG_IS_SECTION_TAG( tags[ j ].id ) || STG_IS_END_TAG( tags[ j ].id ) ) return 0;
			entries += !STG_IS_COMMAND_TAG( tags[ j ].id );
		}
		if( j >= info->tagnum - 1 || tags[ j ].offset < 0 || tags[ j ].offset > tags[ i ].offset ) return 0;
		if( STG_IsControlTag( tags[ i ].id ) && entries == 0 ) return 0;
		i = j;
	}
	return resources > 0 && ( u_long64 )info->cnf_size +
		( u_long64 )( sections + 1 ) * sizeof( STG_SECTION ) <= info->buffer_capacity;
}

static int valid_tag_span( STG_LOAD_INFO const *info, STG_TAG const *tag, int count )
{
	return tag >= info->datacnf->tags && tag <= info->datacnf->tags + info->tagnum &&
		count <= info->datacnf->tags + info->tagnum - tag;
}

u_int STG_DequeueNext( STG_LOAD_INFO *info, STG_READ_STATUS *rs )
{
	STG_SECTION	*section;
	STG_TAG		*tag;

	section = info->next_read_section_p;
	if( section == NULL ) return 0;

	tag = section->section_tag;
	if( tag == NULL || STG_IS_END_TAG( tag->id ) ){
		info->read_section_p = section;
		info->next_read_section_p = NULL;
		return 0;
	}

	info->read_buf_top = info->next_read_buf_top;
	rs->buffer = info->next_read_buf_top;
	rs->read_size = 0;
	rs->intr_size = -1;

	if( STG_IS_COMPRESSED_TAG( ( tag + 1 )->id ) ){
		rs->total_size = STG_COMPRESSED_SIZE( ( tag + 1 )->id );
		STG_ActiveDecoder->org_size = tag->offset;
		STG_ActiveDecoder->decoded_size = 0;
		STG_ActiveDecoder->command = STG_DEC_COMPRESSED_READ;
	} else {
		rs->total_size = tag->offset;
		STG_ActiveDecoder->command = STG_DEC_NORMAL_READ;
	}

	info->callback_step = CB_STEP_SECTION_LOAD;
	info->read_section_p = section;
	info->next_read_section_p = NULL;

	return 1;
}

void STG_OnSegmentComplete( STG_READ_STATUS *rs )
{
	STG_LOAD_INFO	*info;
	int				size;

	info = active_load;

	switch( info->callback_step ){
	  case CB_STEP_STARTUP:
		STG_CipherKey = 0xA78925D9 + ( info->current_stage_id << 7 ) + info->current_stage_id
			+ STG_StageIndex[ FS_CurrentLayer ].header.seed;
		STG_CipherStep = 0x7A88FB59 + ( info->current_stage_id << 7 ) + info->current_stage_id;
		STG_CipherXor( info->buffertop, FS_SECTOR_SIZE );

		stage_data.directory = info->datacnf = info->buffertop;
		info->tagnum = info->datacnf->tagnum;
		if( info->tagnum <= 0 || info->tagnum >
			( INT_MAX - FS_SECTOR_SIZE - ( int )sizeof( STG_DATACNF ) ) / ( int )sizeof( STG_TAG ) ){
			info->error = STG_ERROR_FORMAT;
			STG_RequestStop( info->decoder );
			break;
		}
		size = sizeof( STG_DATACNF ) + sizeof( STG_TAG ) * info->tagnum;
		if( ( u_int )FS_SECTOR_ALIGN( size ) > info->buffer_capacity ){
			info->error = STG_ERROR_FORMAT;
			STG_RequestStop( info->decoder );
			break;
		}
		stage_data.directory_size = info->cnf_size = size;
		info->cnf_p = info->datacnf->tags;

		size = FS_SECTOR_ALIGN( size );
		if( rs->read_size < size ){
			rs->intr_size = size - rs->read_size;
			info->callback_step = CB_STEP_DATACNF_LOAD;
			break;
		}
		info->callback_step = CB_STEP_DATACNF_LOAD;

	  case CB_STEP_DATACNF_LOAD:
		if( rs->read_size > FS_SECTOR_SIZE ){
			STG_CipherXor( ( char * )info->buffertop + FS_SECTOR_SIZE, rs->read_size - FS_SECTOR_SIZE );
		}
		if( !validate_directory( info ) ){
			info->error = STG_ERROR_FORMAT;
			STG_RequestStop( info->decoder );
			break;
		}

		if( STG_IS_SECTION_END( info->cnf_p->id ) ){
			info->cnf_p++;
		}
		info->next_read_section_p = NULL;
		info->read_section_p = NULL;
		info->callback_step = CB_STEP_SLEEP;
		rs->read_size = rs->total_size;
		break;

	  case CB_STEP_SECTION_LOAD:
		if( info->overlay_buffer != NULL && rs->buffer == info->overlay_buffer ){
			int imported = GM_CommitStageImage( info->overlay_buffer, info->decoder->org_size );
			GS_NativeFreeStageOverlay( info->overlay_buffer );
			info->overlay_buffer = NULL;
			if( !imported ){
				info->error = STG_ERROR_FORMAT;
				STG_RequestStop( info->decoder );
				break;
			}
		}
		if( STG_DequeueNext( info, rs ) == 0 ){
			info->callback_step = CB_STEP_SLEEP;
			rs->read_size = rs->total_size;
		}
		break;
	}
}

void *STG_AllocSection( u_int size, u_int key, u_char align, int initType )
{
	void	*p;

	if( initType == GV_INIT_RESIDENT ){
		p = load_alloc( active_load, size, 1, align );
	} else {
		p = load_alloc( active_load, size, 2, align );
	}
	if( p == NULL ) return NULL;
	if( key != 0 ){
		if( FS_RegisterResource( key, p, size ) < 0 ){
			active_load->error = STG_ERROR_RESOURCE;
			return NULL;
		}
		publish_allocation( active_load, p );
	}
	return p;
}

void *STG_AllocSegmentBuffer( STG_LOAD_INFO *info, STG_TAG *tag )
{
	void	*buf;
	int		size;

	size = tag->offset;
	buf = load_alloc( info, size, 2, 128 );
	if( buf == NULL ) return NULL;
	info->next_read_buf_top = buf;
	InvalidDCache( buf, ( char * )buf + size );
	return buf;
}

int STG_SubmitTagRequest( int pos, void *dest, STG_TAG *tag )
{
	if( STG_IS_COMPRESSED_TAG( ( tag + 1 )->id ) ){
		STG_RequestCompressed( dest, pos, FS_SECTOR_ALIGN( STG_COMPRESSED_SIZE( ( tag + 1 )->id ) ),
			tag->offset, STG_OnSegmentComplete, ( u_int )-1 );
		return 1;
	}
	STG_RequestRaw( dest, pos, tag->offset, STG_OnSegmentComplete, ( u_int )-1 );
	return 0;
}

STG_LOAD_INFO *STG_LoadInit( char const *name )
{
	STG_LOAD_INFO	*info;
	STG_DECODER		*ctx;
	u_int			size;
	int				pos;
	int				start_tick;

	start_tick = DG_TickCount;
	DBG_Printf( "LOAD START TICK = %d\n", start_tick );
	load_error = 0;
	if( active_load != NULL ){
		load_error = STG_ERROR_BUSY;
		return NULL;
	}
	pos = STG_FindEntry( name );
	if( pos <= 0 ){
		load_error = STG_ERROR_STAGE;
		return NULL;
	}

	info = active_load = MEM_Alloc( sizeof( STG_LOAD_INFO ), 2, 16 );
	if( info == NULL ){
		load_error = STG_ERROR_MEMORY;
		return NULL;
	}
	memset( info, 0, sizeof( STG_LOAD_INFO ) );
	info->start_tick = start_tick;
	info->callback_step = CB_STEP_STARTUP;
	info->init_step = IN_STEP_STARTUP;

	size = MEM_GetLargestFreeSize( 2 );
	DBG_Printf( "LOAD MEMORY %d\n", size );
	if( size < sizeof( STG_DECODER ) + 0xc0 + FS_SECTOR_SIZE ){
		info->error = STG_ERROR_MEMORY;
		STG_LoadFinish( info );
		return NULL;
	}
	size -= sizeof( STG_DECODER ) + 0x80;

	info->buffertop = MEM_Alloc( size - 64, 2, 64 );
	info->buffer_capacity = size - 64;
	if( info->buffertop == NULL ){
		info->error = STG_ERROR_MEMORY;
		STG_LoadFinish( info );
		return NULL;
	}

	ctx = MEM_Alloc( sizeof( STG_DECODER ), 2, 64 );
	if( ctx == NULL ){
		info->error = STG_ERROR_MEMORY;
		STG_LoadFinish( info );
		return NULL;
	}
	memset( ctx, 0, sizeof( STG_DECODER ) );
	info->decoder = ctx;
	ctx->sem = GS_NativeCreateSema( 0, 1 );
	if( ctx->sem != NULL ) ctx->read_sem = GS_NativeCreateSema( 0, 1 );
	if( ctx->read_sem != NULL ) ctx->finished_sem = GS_NativeCreateSema( 0, 1 );
	if( ctx->finished_sem == NULL || !STG_CreateDecoderThread( ctx ) ){
		info->error = STG_ERROR_THREAD;
		STG_LoadFinish( info );
		return NULL;
	}

	info->stage_top_pos = pos;
	stage_data.start_sector = pos;
	info->current_stage_id = STR_Strcode( ( u_char const * )name );

	while( GMD_GetStat() != 0 ){
		if( ( GMD_GetStat() & STG_READ_ERROR ) != 0 ){
			info->error = STG_ERROR_READ;
			STG_LoadFinish( info );
			return NULL;
		}
	}
	FlushCache( 0 );

	STG_RequestRaw( info->buffertop, pos, info->buffer_capacity, STG_OnSegmentComplete, FS_SECTOR_SIZE );
	FS_CdStageSet( ( char * )name );

	return info;
}

static int load_fail( STG_LOAD_INFO *info, int error )
{
	if( info->error == 0 ) info->error = error;
	return info->error;
}

static int load_update( STG_LOAD_INFO *info )
{
	int	result;

	result = 1;
	if( ( u_int )info->init_step < 6 ){
		switch( info->init_step ){

		  case IN_STEP_STARTUP:
			if( info->callback_step > CB_STEP_DATACNF_LOAD ){
				STG_SECTION	*sinfo;
				STG_TAG		*tag;
				int			i, n, pos, size, binaryStarted;

				binaryStarted = 0;
				sinfo = ( STG_SECTION * )( ( char * )info->buffertop + info->cnf_size );
				info->section_info = sinfo;
				n = 0;
				tag = info->datacnf->tags;
				pos = FS_SECTOR_ALIGN( info->cnf_size );

				for( i = 0; i < info->tagnum; i++ ){
					if( STG_IS_SECTION_TAG( tag->id ) && !STG_IS_SECTION_END( tag->id ) ){
						DBG_Printf( "SECTION %X %X %X\n", sinfo, tag->id, tag->offset );
						if( tag->id == STG_ID_BINARY ){

							info->callback_step = CB_STEP_SECTION_LOAD;
							if( !STG_IS_COMPRESSED_TAG( tag[ 1 ].id ) ) return load_fail( info, STG_ERROR_FORMAT );
							info->overlay_buffer = GS_NativeAllocStageOverlay( tag->offset );
							if( info->overlay_buffer == NULL ) return load_fail( info, STG_ERROR_MEMORY );
							STG_SubmitTagRequest( -1, info->overlay_buffer, tag );
							binaryStarted = 1;
						}
						if( STG_IsControlTag( tag->id ) ){
							sinfo->section_tag = tag;
							sinfo->section_addr = NULL;
							sinfo->section_top = pos / FS_SECTOR_SIZE;
							if( STG_IS_COMPRESSED_TAG( ( tag + 1 )->id ) ){
								pos += FS_SECTOR_ALIGN( STG_COMPRESSED_SIZE( ( tag + 1 )->id ) );
							} else {
								pos += FS_SECTOR_ALIGN( tag->offset );
							}
							sinfo++;
							n++;
						}
					}
					tag++;
				}
				sinfo->section_tag = NULL;
				sinfo->section_addr = NULL;
				n++;
				size = info->cnf_size + sizeof( STG_SECTION ) * n;

				DBG_Printf( "TAG SIZE %d : %d\n", size, info->cnf_size );
				MEM_ShrinkBlock( info->buffertop, size );

				info->init_step = IN_STEP_INITIALIZE;
				{
					STG_SECTION	*top;

					top = info->section_info;
					info->read_section_p = top;
					if( top->section_tag->id == STG_ID_BINARY ){
						top++;
					}
					info->init_section_p = top;
					info->init_type = STG_ClassifyTag( top->section_tag->id );
					info->cnf_p = top->section_tag + 1;
					if( STG_IS_COMMAND_TAG( info->cnf_p->id ) ){
						info->cnf_p++;
					}
				}
				if( !binaryStarted ){
					STG_SECTION	*section;

					section = info->read_section_p;
					section->section_addr = STG_AllocSegmentBuffer( info, section->section_tag );
					if( section->section_addr == NULL ) return info->error;
					info->callback_step = CB_STEP_SECTION_LOAD;
					info->next_read_section_p = NULL;

					STG_SubmitTagRequest( info->stage_top_pos + section->section_top,
						info->next_read_buf_top, section->section_tag );
				}
			}

		  case IN_STEP_INITIALIZE:
			if( info->read_section_p == NULL ) break;
			if( info->next_read_section_p == NULL ){
				STG_SECTION	*section;

				section = info->read_section_p + 1;
				if( section->section_tag == NULL ){
					info->init_step = IN_STEP_INITIALIZE_LAST;
					info->next_read_section_p = section;
					if( info->callback_step == CB_STEP_SLEEP ){
						info->read_section_p = section;
					}
				} else {
						section->section_addr = STG_AllocSegmentBuffer( info, section->section_tag );
						if( section->section_addr == NULL ) return info->error;
					if( info->callback_step == CB_STEP_SLEEP ){
						info->callback_step = CB_STEP_SECTION_LOAD;
						info->read_section_p = section;
						info->next_read_section_p = NULL;
						STG_SubmitTagRequest( info->stage_top_pos + section->section_top,
							info->next_read_buf_top, section->section_tag );
					} else {
						info->next_read_section_p = section;
					}
				}
			}

		  case IN_STEP_INITIALIZE_LAST:
			for( ;; ){
				STG_SECTION	*section;
				STG_TAG		*cnf;
				void		*datatop;

				section = info->init_section_p;
				if( section > info->read_section_p ) break;

				cnf = info->cnf_p;
				if( !valid_tag_span( info, cnf, 2 ) ) return load_fail( info, STG_ERROR_FORMAT );
				if( STG_IS_COMMAND_TAG( cnf->id ) ){
					if( STG_IS_BINTAB_TAG( cnf->id ) ){
						int				count, allocSize;
						STG_BINARY_HDR	*hdr;
						void			*data;
						int				i;

						count = ( u_int )( cnf + 1 )->offset >> 24;
						if( count == 0 || cnf->offset < 0 || cnf->offset > section->section_tag->offset )
							return load_fail( info, STG_ERROR_FORMAT );
						if( ( ( u_int )cnf[ 1 ].offset & STG_BINTAB_MASK ) > INT_MAX / FS_SECTOR_SIZE )
							return load_fail( info, STG_ERROR_FORMAT );
						allocSize = count * sizeof( STG_BINTAB_ENTRY ) + sizeof( STG_BINARY_HDR );
						hdr = STG_AllocSection( allocSize, 0, 16, info->init_type );
						if( hdr == NULL ) return info->error;
						memset( hdr, 0, allocSize );
						hdr->id = cnf->id & STG_BINTAB_MASK;
						hdr->total_size = ( ( cnf + 1 )->offset & STG_BINTAB_MASK ) << 11;
						hdr->count = count;

						if( info->init_type == GV_INIT_RESIDENT ){
							data = STG_AllocSection( hdr->total_size, 0, 128, GV_INIT_RESIDENT );
							if( data == NULL ) return info->error;
						} else {
							if( hdr->total_size > ( u_int )( section->section_tag->offset - cnf->offset ) )
								return load_fail( info, STG_ERROR_FORMAT );
							data = ( char * )section->section_addr + cnf->offset;
						}
						for( i = 0; i < ( int )hdr->count; i++ ){
							hdr->entries[ i ].state = 0;
							hdr->entries[ i ].directory = ( u_char * )data +
								( hdr->total_size / hdr->count ) * i;
						}
						if( FS_RegisterResource( hdr->id | STG_BINTAB_KEY_FLAG, hdr, allocSize ) < 0 )
							return load_fail( info, STG_ERROR_RESOURCE );
						publish_allocation( info,
							info->init_type == GV_INIT_RESIDENT ? data : section->section_addr );
						publish_allocation( info, hdr );

						info->cnf_p = cnf + 2;
						info->binary_info = hdr;
						info->resume_step = info->init_step;
						info->init_step = IN_STEP_BINARY;
						break;
					}
					cnf++;
				}
				if( !valid_tag_span( info, cnf, 2 ) || cnf->offset < 0 ||
					cnf[ 1 ].offset < cnf->offset || cnf[ 1 ].offset > section->section_tag->offset )
					return load_fail( info, STG_ERROR_FORMAT );

				if( section == info->read_section_p ){
					if( STG_GetProgress() <= ( u_int )( cnf + 1 )->offset ) break;
				}

				datatop = ( char * )section->section_addr + cnf->offset;
				if( info->init_type == GV_INIT_RESIDENT ){
					int		size;
					void	*p;

					size = ( cnf + 1 )->offset - cnf->offset;
					p = load_alloc( info, size, 1, ( ( u_int )cnf->id >> 24 ) == 3 ? 128 : 16 );
					if( p == NULL ) return info->error;
					memcpy( p, datatop, size );
					datatop = p;
				}
				DBG_Printf( "Loadinit %X %X %X\n", datatop, cnf->id, ( cnf + 1 )->offset );
				publish_allocation( info, section->section_addr );
				publish_allocation( info, datatop );
				if( FS_DispatchLoad( datatop, cnf->id, info->init_type, ( cnf + 1 )->offset - cnf->offset ) < 0 )
					return load_fail( info, STG_ERROR_RESOURCE );

				cnf++;
				if( STG_IS_SECTION_END( cnf->id ) ){
					STG_TAG	*isec;

					info->init_section_p++;
					isec = info->init_section_p->section_tag;
					if( isec == NULL ){
						info->init_step = IN_STEP_END;
						STG_RequestStop( STG_ActiveDecoder );
						result = 0;
						break;
					}
					info->init_type = STG_ClassifyTag( isec->id );
					cnf = isec + 1;
				}
				info->cnf_p = cnf;
			}
			break;

		  case IN_STEP_BINLOAD:
			break;

		  case IN_STEP_BINARY:
			{
				STG_SECTION		*section;
				STG_BINARY_HDR	*hdr;
				STG_TAG			*cnf;
				int				j, size;
				void			*dest;

				section = info->init_section_p;
				hdr = info->binary_info;

				for( cnf = info->cnf_p ;; cnf += 1 ){
					if( !valid_tag_span( info, cnf, 2 ) ) return load_fail( info, STG_ERROR_FORMAT );
					if( STG_IS_BINTAB_TAG( cnf->id ) ){

						cnf += 1;
						info->binary_info = NULL;
						info->init_step = info->resume_step;
						break;
					}
					if( section == info->read_section_p ){
						if( STG_GetProgress() <= ( u_int )( cnf + 1 )->offset ) break;
					}

					j = 0;
					if( hdr->count > 0 && hdr->entries[ 0 ].state != 0 ){
						for( j = 1; j < ( int )hdr->count; j++ ){
							if( hdr->entries[ j ].state == 0 ) break;
						}
					}
					if( j >= ( int )hdr->count || cnf->offset < 0 || cnf[ 1 ].offset < cnf->offset ||
						cnf[ 1 ].offset > section->section_tag->offset ||
						( u_int )( cnf[ 1 ].offset - cnf->offset ) > hdr->total_size / hdr->count )
						return load_fail( info, STG_ERROR_FORMAT );
					dest = hdr->entries[ j ].directory;
					if( dest == NULL || ( uintptr_t )dest % FS_TAG_DIRECTORY_ALIGNMENT != 0 )
						return load_fail( info, STG_ERROR_FORMAT );

					if( info->init_type == GV_INIT_RESIDENT ){
						size = ( cnf + 1 )->offset - cnf->offset;
						if( !FS_ValidateTaggedDirectory(
							( char * )section->section_addr + cnf->offset, size ) )
							return load_fail( info, STG_ERROR_FORMAT );
						memcpy( dest, ( char * )section->section_addr + cnf->offset, size );
					}
					if( !FS_ValidateTaggedDirectory( dest, cnf[ 1 ].offset - cnf->offset ) )
						return load_fail( info, STG_ERROR_FORMAT );
					hdr->entries[ j ].data_size = cnf[ 1 ].offset - cnf->offset;
					if( FS_LoadTaggedEntries( dest, hdr->entries[ j ].data_size, info->init_type ) < 0 )
						return load_fail( info, STG_ERROR_RESOURCE );
				}
				info->cnf_p = cnf;
			}
			break;

		  case IN_STEP_END:
			result = 0;
			break;
		}
	}

	if( result == 0 && !info->decoder->finished ){
		result = 1;
	}
	return result;
}

int STG_LoadUpdate( STG_LOAD_INFO *info )
{
	int result;
	if( info == NULL || info != active_load ) return STG_ERROR_STAGE;
	GS_NativeLock();
	if( info->error == 0 ) info->error = info->decoder->error;
	if( info->error == 0 ) result = load_update( info );
	else result = info->error;
	if( result < 0 ) STG_RequestStop( info->decoder );
	GS_NativeUnlock();
	return result;
}

int STG_LoadFinish( STG_LOAD_INFO *info )
{
	STG_DECODER *ctx;
	STG_LOAD_ALLOCATION *allocation, *next;
	int result;
	if( info == NULL || info != active_load ) return 0;
	ctx = info->decoder;
	if( ctx != NULL ){
		STG_RequestStop( ctx );
		if( ctx->thread_started ) GS_NativeWaitSema( ctx->finished_sem );
		if( info->error == 0 ) info->error = ctx->error;
		GS_NativeDeleteSema( ctx->sem );
		GS_NativeDeleteSema( ctx->read_sem );
		GS_NativeDeleteSema( ctx->finished_sem );
		MEM_Free( ctx );
	}
	if( info->error == 0 && info->init_step != IN_STEP_END ) info->error = STG_ERROR_CANCELLED;
	GS_NativeFreeStageOverlay( info->overlay_buffer );
	info->overlay_buffer = NULL;
	result = info->error;
	for( allocation = info->allocations; allocation != NULL; allocation = next ){
		next = allocation->next;
		if( result < 0 && !allocation->published ) MEM_Free( allocation->data );
		free( allocation );
	}
	if( result < 0 && info->buffertop != NULL ){
		if( stage_data.directory == info->buffertop ) memset( &stage_data, 0, sizeof( stage_data ) );
		MEM_Free( info->buffertop );
	}
	DBG_Printf( "LOAD END TICK %d %d\n", DG_TickCount, DG_TickCount - info->start_tick );
	active_load = NULL;
	STG_ActiveDecoder = NULL;
	MEM_Free( info );
	load_error = result;
	if( result == 0 ) FS_CdStageProgBinFix();
	return result;
}

void STG_CancelActiveLoad( void )
{
	STG_LoadFinish( active_load );
}

void FS_LoadStagePreseek( char *name )
{
	int			i;
	STG_INDEX	*idx;

	if( GMD_GetStat() != 0 ) return;
	if( SD_QueueIsActive() != 0 ) return;

	idx = &STG_StageIndex[ FS_CurrentLayer ];
	for( i = 0; i < idx->header.stagenum; i++ ){
		if( strcmp( idx->entries[ i ].name, name ) == 0 ){
			GMD_SendCmd3( idx->entries[ i ].offset );
		}
	}
}
