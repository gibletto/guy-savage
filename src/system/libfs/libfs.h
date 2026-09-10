#ifndef __LIBFS_H__
#define __LIBFS_H__

#include "../../include/mgs_type.h"
#include "../libgv/libgv.h"
#include "loader_types.h"
#include "native_thread.h"
#include "pc_io.h"

typedef struct _FS_FILE_INFO {
	char		*name ;
	int			pos ;
	u_char		mode ;
	u_char		layer ;
	u_char		alt ;
	u_char		pad ;
} FS_FILE_INFO ;

extern FS_FILE_INFO		FS_FileTable[] ;
extern int					FS_CurrentLayer ;

#define FS_FILE_MODE_CD		0
#define FS_FILE_MODE_HDU	1
#define FS_FILE_MODE_DEV	2

#define FS_MEDIA_DISC		0

#define FS_FILE_STAGE		0
#define FS_FILE_VOX			2
#define FS_FILE_SLOT			5

#define FS_GET_FILE_POS( _n )			FS_FileTable[ (_n) ].pos
#define FS_GET_FILE_ALT_POS( _n )		FS_FileTable[ FS_FileTable[ (_n) ].alt ].pos
#define FS_GET_FILE_ALT_LAYER( _n )		FS_FileTable[ FS_FileTable[ (_n) ].alt ].layer

#define FS_SECTOR_SIZE			2048

/* A resource key is a file-type tag in its high byte over a 24-bit name hash.
   FS_DispatchLoad() picks the loader by that tag (bit 31 of the byte marks an
   import-style loader, hence the 0x7f); the codes below are the ones the game
   actually registers a loader for. */
#define FS_RESID_MASK			0x00ffffffU
#define FS_RESID_TYPE_SHIFT		24
#define FS_RESID_TYPE( _key )	( ( ( u_int )( _key ) >> FS_RESID_TYPE_SHIFT ) & 0x7fU )
#define FS_RESID_KEY( _type, _id )		( ( ( u_int )( _type ) << FS_RESID_TYPE_SHIFT ) | 	  ( ( u_int )( _id ) & FS_RESID_MASK ) )

#define FS_RESID_INIT_BIN		0x01
#define FS_RESID_SCRIPT			0x02
#define FS_RESID_TRI			0x03
#define FS_RESID_LIGHT			0x06
#define FS_RESID_MAR			0x08
#define FS_RESID_SAR			0x09
#define FS_RESID_FAR			0x0a
/* Both model types go through AN_GetModelResource(); which of MDC or MDB a
   resource really is comes from the file magic, not from the key. */
#define FS_RESID_MODEL_A		0x0d
#define FS_RESID_MODEL_B		0x0e
#define FS_RESID_HZT			0x15
#define FS_RESID_HZ2			0x16
#define FS_RESID_CVD			0x1d
#define FS_RESID_CVG			0x20
#define FS_RESID_EFG			0x21
#define FS_RESID_AREA_LAYOUT	0x24
#define FS_RESID_TAG_GROUP		0x60
#define FS_SECTOR_ALIGN( a )	( ( ( (a) + FS_SECTOR_SIZE - 1 ) / FS_SECTOR_SIZE ) * FS_SECTOR_SIZE )

typedef struct _STG_INDEX_HEADER {
	u_int		seed ;
	short		version ;
	short		sector ;
	short		stagenum ;
	short		padding ;
	int			install_size ;
} STG_INDEX_HEADER ;

typedef struct _STG_ENTRY {
	char		name[ 8 ] ;
	int			offset ;
} STG_ENTRY ;

typedef struct _STG_INDEX {
	STG_INDEX_HEADER	header ;
	STG_ENTRY			*entries ;
} STG_INDEX ;

extern STG_INDEX	STG_StageIndex[ 2 ] ;

#define STG_DEC_READBUFFER		0x20000
/* What inflate bump-allocates out of the work buffer we hand it; its state
   structs hold pointers, so the reserve moves with pointer width.  zlib.h's
   ZLIB_INFLATE_WORK_SIZE is the same number, and stagezcd.c pins them equal. */
#define STG_DEC_WORK_SIZE		( 0xB220 + 14 * sizeof( void * ) )
#define STG_DEC_STACK_SIZE		0x4000

#define STG_DEC_IDLE				0
#define STG_DEC_COMPRESSED_READ		1
#define STG_DEC_NORMAL_READ		2
#define STG_DEC_END				3

enum {
	STG_LOAD_COMPLETE = 0,
	STG_LOAD_PENDING = 1,
	STG_ERROR_MEMORY = -1,
	STG_ERROR_STAGE = -2,
	STG_ERROR_THREAD = -3,
	STG_ERROR_READ = -4,
	STG_ERROR_DECODE = -5,
	STG_ERROR_FORMAT = -6,
	STG_ERROR_RESOURCE = -7,
	STG_ERROR_CANCELLED = -8,
	STG_ERROR_BUSY = -9
} ;

typedef GMD_READ_STATUS STG_READ_STATUS ;

typedef struct _STG_DECODER {
	u_char				read_buffer[ 2 ][ STG_DEC_READBUFFER ] ;
	STG_READ_STATUS		read_status ;
	int					thread_started ;
	GS_SEMAPHORE		*sem ;
	int					command ;
	int					which ;
	int					org_size ;
	int					decoded_size ;
	void				( *callback )( STG_READ_STATUS *rs ) ;
	u_char				zlib_buf[ NORM16( STG_DEC_WORK_SIZE ) ] ;
	GS_SEMAPHORE		*read_sem ;
	GS_SEMAPHORE		*finished_sem ;
	int stop_requested ;
	int finished ;
	int error ;
} STG_DECODER ;

extern STG_DECODER	*STG_ActiveDecoder ;
extern u_int		STG_CipherKey ;
extern u_int		STG_CipherStep ;

#define STG_ID_SECTION_END		0x7F000000
#define STG_ID_NOCACHE			0x7F000001
#define STG_ID_CACHE			0x7F000002
#define STG_ID_RESIDENT			0x7F000003
#define STG_ID_SOUND				0x7F000010
#define STG_ID_BINARY			0x7F010000

#define STG_IS_SECTION_TAG( a )		( ( (a) & 0xFF000000 ) == 0x7F000000 )
#define STG_IS_SECTION_END( a )		( (a) == STG_ID_SECTION_END )
#define STG_IS_END_TAG( a )			( (a) == 0 )
#define STG_IS_COMPRESSED_TAG( a )	( ( (a) & 0xFF000000 ) == 0x7E000000 )
#define STG_COMPRESSED_SIZE( a )	( (a) & 0x00FFFFFF )
#define STG_IS_COMMAND_TAG( a )		( ( (a) & 0xF0000000 ) == 0x70000000 )

#define STG_ID_BINTAB			0x7D000000
#define STG_IS_BINTAB_TAG( a )		( ( (a) & 0xFF000000 ) == STG_ID_BINTAB )

#define CB_STEP_STARTUP		0
#define CB_STEP_DATACNF_LOAD	1
#define CB_STEP_SECTION_LOAD	2
#define CB_STEP_SLEEP			3

#define IN_STEP_STARTUP			0
#define IN_STEP_BINLOAD			1
#define IN_STEP_INITIALIZE		2
#define IN_STEP_INITIALIZE_LAST	3
#define IN_STEP_BINARY			4
#define IN_STEP_END				5

typedef struct _STG_TAG {
	int			id ;
	int			offset ;
} STG_TAG ;

typedef struct _STG_DATACNF {
	int			tagnum ;
	STG_TAG		tags[] ;
} STG_DATACNF ;

typedef struct _STG_STAGE_DATA {
	STG_DATACNF const *directory ;
	int directory_size ;
	int start_sector ;
} STG_STAGE_DATA ;

typedef char STG_DATACNF_layout_check[
	sizeof( STG_TAG ) == 8 && offsetof( STG_TAG, offset ) == 4 &&
	sizeof( STG_DATACNF ) == 4 && offsetof( STG_DATACNF, tags ) == 4 ? 1 : -1 ] ;

STG_STAGE_DATA const *STG_GetStageData( void ) ;

typedef struct _STG_SECTION {
	STG_TAG		*section_tag ;
	void		*section_addr ;
	int			section_top ;
} STG_SECTION ;

#define STG_BINTAB_MASK			0x00FFFFFF
#define STG_BINTAB_KEY_FLAG		0x60000000

typedef struct _STG_BINTAB_ENTRY {
	u_int		state ;
	u_char		*directory ;
	u_int		data_size ;
} STG_BINTAB_ENTRY ;

typedef struct _STG_BINARY_HDR {
	u_int				id ;
	u_int				total_size ;
	u_int				count ;
	STG_BINTAB_ENTRY	entries[] ;
} STG_BINARY_HDR ;

typedef struct _STG_LOAD_INFO {
	int				stage_top_pos ;
	void			*buffertop ;
	int				callback_step ;
	int				init_step ;
	int				cnf_size ;
	int				tagnum ;
	STG_DATACNF		*datacnf ;
	STG_SECTION		*section_info ;
	STG_SECTION		*read_section_p ;
	void			*read_buf_top ;
	STG_SECTION		*next_read_section_p ;
	void			*next_read_buf_top ;
	STG_SECTION		*init_section_p ;
	int				init_type ;
	STG_TAG			*cnf_p ;
	STRCODE			current_stage_id ;
	STG_BINARY_HDR	*binary_info ;
	int				resume_step ;
	int				start_tick ;
	STG_DECODER *decoder ;
	u_int buffer_capacity ;
	int error ;
	struct _STG_LOAD_ALLOCATION *allocations ;
	void *overlay_buffer ;
} STG_LOAD_INFO ;

#define FS_TAG_DIRECTORY_ALIGNMENT 4u

typedef struct _GM_BIN_HEADER {
	u_int image_start;
	u_int bss_start;
	u_int bss_end;
	u_int constructors;
} GM_BIN_HEADER ;

typedef char GM_BIN_HEADER_layout_check[ sizeof(GM_BIN_HEADER) == 16 ? 1 : -1 ];

#define GM_INITBIN_LOAD_ADDR	0x212980

void	fs_str_toupper( char *str ) ;
void	FS_CdFileSetup( FS_FILE_INFO *finfo ) ;
void	FS_CdStageProgBinFix( void ) ;

void	FS_StartDaemon( void ) ;
void	FS_CdStageSet( char *stage ) ;
int		FS_GetDiscStatus( void ) ;
int		FS_MediaType( void ) ;
void	FS_CdInit( void ) ;
void	FS_LoadFileRequest( int fileno, int offset, int size, void *buffer ) ;
int		FS_LoadFileSync( void ) ;

void	STG_CipherSeed( u_short *key ) ;
void	STG_CipherXor( void *buf, int size ) ;
void	STG_SignalReadDone( void ) ;
int		STG_ReadSectorsAsync( void *dst, int lsn, int size ) ;
void	STG_InflateWorker( STG_DECODER *ctx ) ;
void	STG_RawWorker( STG_DECODER *ctx ) ;
u_int	STG_GetProgress( void ) ;
void	STG_DecoderThread( STG_DECODER *ctx ) ;
void	STG_RequestCompressed( void *dest, int pos, u_int size, u_int orgSize, GMD_READ_CALLBACK callback, u_int intrSize ) ;
void	STG_RequestRaw( void *dest, int pos, u_int size, GMD_READ_CALLBACK callback, u_int intrSize ) ;
int		STG_CreateDecoderThread( STG_DECODER *ctx ) ;
void	STG_RequestStop( STG_DECODER *ctx ) ;
void	STG_HeaderReadCallback( STG_READ_STATUS *rs ) ;
void	STG_LoadIndex( int alt ) ;

int		STG_FindEntry( char const *name ) ;
u_int	STG_IsControlTag( int tag ) ;
u_int	STG_ClassifyTag( int tag ) ;
u_int	STG_DequeueNext( STG_LOAD_INFO *info, STG_READ_STATUS *rs ) ;
void	STG_OnSegmentComplete( STG_READ_STATUS *rs ) ;
void	*STG_AllocSection( u_int size, u_int key, u_char align, int initType ) ;
void	*STG_AllocSegmentBuffer( STG_LOAD_INFO *info, STG_TAG *tag ) ;
int		STG_SubmitTagRequest( int pos, void *dest, STG_TAG *tag ) ;
STG_LOAD_INFO	*STG_LoadInit( char const *name ) ;
int		STG_LoadUpdate( STG_LOAD_INFO *info ) ;
int		STG_LoadFinish( STG_LOAD_INFO *info ) ;
void	STG_CancelActiveLoad( void ) ;
int		STG_GetLoadError( void ) ;
char const *STG_LoadErrorString( int error ) ;
void	FS_LoadStagePreseek( char *name ) ;

int		FS_ValidateTaggedDirectory( void const *data, u_int size ) ;
int		FS_LoadTaggedEntries( void *data, u_int size, int mode ) ;
void	FS_RegisterTagHandler( void ) ;


void	GameMainThread( void *arg ) ;

int		GM_RebootFromMainArgs( void ) ;

int				GM_InitScript( void ) ;
int				GM_LoadInitBin( void *data, u_int id, int mode, u_int size ) ;
void			GM_ResetAllSystems( void ) ;
void			GM_InitAVSystems( void ) ;

void	GM_NullStub( void ) ;
void	GM_NullStub2( void ) ;
void	GM_InitTaskSystems( void ) ;
void	GM_ResetTaskSystems( void ) ;
void	GM_ResetSubsystemsForStage( void ) ;

#endif
