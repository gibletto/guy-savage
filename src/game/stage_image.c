#include "stage_image.h"
#include "../system/libfs/libfs.h"
#include "../stage/mgs00/area.h"
#include "../stage/mgs00/color_fade.h"
#include "../stage/mgs00/script_lists.h"
#include "../stage/mgs00/wind_manager.h"
#include "../stage/mgs00/menuprim.h"
#include "../stage/mgs00/effect_palette.h"
#include "../stage/mgs00/screen_filter.h"
#include "../stage/mgs00/break_callback_primitive.h"
#include "../stage/mgs00/frame_feedback_effects.h"
#include "../stage/mgs00/footstamp.h"
#include "../stage/mgs00/footstamp_source.h"
#include "../stage/mgs00/pole.h"
#include "../stage/mgs00/John_reaction_effects.h"
#include <string.h>
#include <stdlib.h>

typedef struct {
	u_int address;
	u_int size;
	void (*reset)( void );
} STAGE_STATE_REGION;

static STAGE_STATE_REGION const initialized_state[] = {
	{ 0x212b78, 8, MGS00_ResetFootstampSourceData },
	{ 0x212b88, 8, MGS00_ResetFootstampData },
	{ 0x214410, 8, MGS00_ResetBreakPrimitiveData },
	{ 0x214418, 8, MGS00_ResetBloodImpactData },
	{ 0x214428, 8, MGS00_ResetColorFadeData },
	{ 0x214458, 0x28, MGS00_ResetScreenFilterData },
	{ 0x214480, 24, MGS00_ResetAreaData },
	{ 0x21a6d0, 8, MGS00_ResetWindData },
	{ 0x21a6d8, 12, MGS00_ResetMenuPrimData },
	{ 0x21afb0, 32, MGS00_ResetPoleData }
};

static STAGE_STATE_REGION const bss_state[] = {
	{ 0x2dab00, 0x600, MGS00_ResetEffectPalettes },
	{ 0x2db3f0, 0xce0, MGS00_ResetScreenFilterBackup },
	{ 0x2dc0d0, 0xb0, MGS00_ResetAreaBss },
	{ 0x2dc1c8, 0x30c, MGS00_ResetScriptLists },
	{ 0x2dc630, 0x610, MGS00_ResetReactionGeometry },
	{ 0x2e60c0, 0x14, MGS00_ResetScreenFilterPacks }
};

typedef struct {
	u_int class_id;
	u_int address;
} STAGE_CONSTRUCTOR;

typedef struct {
	GM_BIN_HEADER header;
	u_int constructors;
	STAGE_CONSTRUCTOR *entries;
	int valid;
} STAGE_IMAGE;

static STAGE_IMAGE stage_image;

static u_int read_u32( u_char const *data )
{
	return (u_int)data[0] | (u_int)data[1] << 8 |
		(u_int)data[2] << 16 | (u_int)data[3] << 24;
}

static int contains( u_int start, u_int size, u_int address, u_int length )
{
	return address >= start && length <= size && address - start <= size - length;
}

static int complete_regions( STAGE_STATE_REGION const *regions, u_int count,
	u_int start, u_int size )
{
	u_int i;
	if( size == 0 ) return 1;
	for( i = 0; i < count; ++i ){
		STAGE_STATE_REGION const *region = &regions[i];
		if( (u_long64)start < (u_long64)region->address + region->size &&
			(u_long64)region->address < (u_long64)start + size &&
			!contains( start, size, region->address, region->size ) ) return 0;
	}
	return 1;
}

static void reset_regions( STAGE_STATE_REGION const *regions, u_int count,
	u_int start, u_int size )
{
	u_int i;
	for( i = 0; i < count; ++i ){
		if( contains( start, size, regions[i].address, regions[i].size ) ) regions[i].reset();
	}
}

static int disjoint_regions( STAGE_STATE_REGION const *regions, u_int count,
	u_int start, u_int size )
{
	u_int i;
	if( size == 0 ) return 1;
	for( i = 0; i < count; ++i ){
		if( (u_long64)start < (u_long64)regions[i].address + regions[i].size &&
			(u_long64)regions[i].address < (u_long64)start + size ) return 0;
	}
	return 1;
}

static int inspect_image( void const *data, u_int size, STAGE_IMAGE *image )
{
	u_int offset, limit, i, j;
	GM_BIN_HEADER *header = &image->header;
	if( data == NULL || size < sizeof(*header) || size > GS_NativeStageOverlayCapacity() ) return 0;
	header->image_start = read_u32( data );
	header->bss_start = read_u32( (u_char const *)data + 4 );
	header->bss_end = read_u32( (u_char const *)data + 8 );
	header->constructors = read_u32( (u_char const *)data + 12 );
	if( header->image_start != GM_INITBIN_LOAD_ADDR ||
		header->bss_start < header->image_start ||
		header->bss_start - header->image_start > size ||
		header->bss_end < header->bss_start ||
		header->bss_end - header->image_start > GS_NativeStageOverlayCapacity() ||
		header->constructors < header->image_start + sizeof(*header) ||
		(header->constructors & 3) != 0 || header->constructors > header->bss_start ) return 0;
	if( !complete_regions( initialized_state, sizeof(initialized_state) / sizeof(initialized_state[0]),
		header->image_start, size ) ||
		!complete_regions( bss_state, sizeof(bss_state) / sizeof(bss_state[0]),
		header->bss_start, header->bss_end - header->bss_start ) ||
		!disjoint_regions( initialized_state, sizeof(initialized_state) / sizeof(initialized_state[0]),
		header->bss_start, header->bss_end - header->bss_start ) ||
		!complete_regions( bss_state, sizeof(bss_state) / sizeof(bss_state[0]),
		header->image_start, size ) ) return 0;
	for( i = 0; i < sizeof(bss_state) / sizeof(bss_state[0]); ++i ){
		if( !contains( header->image_start, size, bss_state[i].address, bss_state[i].size ) ) continue;
		offset = bss_state[i].address - header->image_start;
		for( j = 0; j < bss_state[i].size; ++j ){
			if( ((u_char const *)data)[offset + j] != 0 ) return 0;
		}
	}
	offset = header->constructors - header->image_start;
	limit = header->bss_start - header->image_start;
	image->constructors = 0;
	while( offset <= limit && 8 <= limit - offset ){
		if( read_u32( (u_char const *)data + offset + 4 ) == 0 ){
			image->valid = 1;
			return 1;
		}
		++image->constructors;
		offset += 8;
	}
	return 0;
}

static void commit_image( STAGE_IMAGE const *image, u_int size )
{
	free( stage_image.entries );
	stage_image = *image;
	reset_regions( initialized_state, sizeof(initialized_state) / sizeof(initialized_state[0]),
		image->header.image_start, size );
	reset_regions( bss_state, sizeof(bss_state) / sizeof(bss_state[0]),
		image->header.image_start, size );
}

int GM_LoadStageImage( void const *data, u_int size )
{
	STAGE_IMAGE image;
	u_int i, offset;
	if( !inspect_image( data, size, &image ) ) return 0;
	image.entries = malloc( ((size_t)image.constructors + 1) * sizeof(*image.entries) );
	if( image.entries == NULL ) return 0;
	offset = image.header.constructors - image.header.image_start;
	for( i = 0; i <= image.constructors; ++i ){
		image.entries[i].class_id = read_u32( (u_char const *)data + offset + i * 8 );
		image.entries[i].address = read_u32( (u_char const *)data + offset + i * 8 + 4 );
	}
	commit_image( &image, size );
	return 1;
}

int GM_CommitStageImage( void const *data, u_int size )
{
	if( !GM_LoadStageImage( data, size ) ){
		stage_image.valid = 0;
		return 0;
	}
	return 1;
}

int GM_ClearStageBss( void )
{
	u_int start, size;
	if( !stage_image.valid ) return 0;
	start = stage_image.header.bss_start;
	size = stage_image.header.bss_end - start;
	reset_regions( bss_state, sizeof(bss_state) / sizeof(bss_state[0]), start, size );
	return 1;
}

int GM_StageConstructors( int *count, u_int *offset )
{
	u_int i;
	*count = 0;
	*offset = 0;
	if( !stage_image.valid ) return 0;
	for( i = 0; i <= stage_image.constructors; ++i ){
		u_int table = stage_image.header.constructors - GM_INITBIN_LOAD_ADDR;
		if( stage_image.entries[i].address == 0 ){
			*count = (int)i;
			*offset = table;
			return 1;
		}
	}
	return 0;
}

int GM_ReadStageConstructor( u_int offset, u_int *class_id, u_int *address )
{
	u_int table;
	if( !stage_image.valid ) return 0;
	table = stage_image.header.constructors - GM_INITBIN_LOAD_ADDR;
	if( offset < table || (offset - table) % 8 != 0 ||
		(offset - table) / 8 > stage_image.constructors ) return 0;
	*class_id = stage_image.entries[(offset - table) / 8].class_id;
	*address = stage_image.entries[(offset - table) / 8].address;
	return 1;
}

void GM_ResetStageConstructor( u_int offset )
{
	u_int table, word;
	if( !stage_image.valid || offset > GS_NativeStageOverlayCapacity() - 8 ) return;
	table = stage_image.header.constructors - stage_image.header.image_start;
	if( offset + 4 < table || (offset + 4 - table) % 4 != 0 ) return;
	word = (offset + 4 - table) / 4;
	if( word / 2 > stage_image.constructors ) return;
	if( word & 1 ) stage_image.entries[word / 2].address = 0;
	else stage_image.entries[word / 2].class_id = 0;
}
