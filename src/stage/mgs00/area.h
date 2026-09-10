#ifndef __MGS00_AREA_H__
#define __MGS00_AREA_H__

#include "../../include/mgs_type.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libfs/loader_types.h"
#include "area_layout.h"

#define MGS00_AREA_RESOURCE_MAX	64
#define MGS00_AREA_BUFFER_MAX	4
#define MGS00_AREA_SELECTION_MAX	32

typedef struct _MGS00_AREA_ENTRY {
	struct _MGS00_AREA_ENTRY	*next ;
	struct _MGS00_AREA_ENTRY	*prev ;
	u_int			key ;
	void			*resource ;
	void			( *release )( void *resource ) ;
} MGS00_AREA_ENTRY ;

typedef struct _MGS00_AREA_LIST {
	MGS00_AREA_ENTRY	head ;
	MGS00_AREA_ENTRY	tail ;
	MGS00_AREA_ENTRY	entries[ MGS00_AREA_RESOURCE_MAX ] ;
	int			count ;
} MGS00_AREA_LIST ;

typedef struct _MGS00_AREA_RESOURCE_SET {
	int	count ;
	u_int	keys[ MGS00_AREA_LOAD_MAX ] ;
	FS_RESOURCE resources[ MGS00_AREA_LOAD_MAX ] ;
} MGS00_AREA_RESOURCE_SET ;

typedef struct _MGS00_AREA_LOAD_WORK {
	ACT_NODE	actor ;
	FVECTOR		position ;
	MGS00_AREA_LAYOUT	*layout ;
	MGS00_AREA_DESCRIPTOR	*currentArea ;
	int		bufferCount ;
	int		bufferSize ;
	u_long64	bufferArea[ MGS00_AREA_BUFFER_MAX ] ;
	void		*buffers[ MGS00_AREA_BUFFER_MAX ] ;
	u_long64	onMemoryAreas ;
	u_long64	loadingArea ;
	u_long64	needAreas ;
	u_long		loadActor ;
	int		loadActive ;
	MGS00_AREA_DESCRIPTOR	*loadingData ;
	void		*loadingBuffer ;
	int		loadingSlot ;
	int		state ;
	int		timer ;
	int		selectionCount ;
	u_int		selectionIds[ MGS00_AREA_SELECTION_MAX ] ;
	u_int		loadingSize ;
} MGS00_AREA_LOAD_WORK ;

typedef struct _MGS00_AREA_READ_STATE {
	int	state ;
	u_int	flags ;
	u_int	startSector ;
	u_int	sector ;
	int	chunkSize ;
	int	totalSize ;
	int	readSize ;
	int	callbackSize ;
	int	timer ;
	u_int	request ;
	void	*buffer ;
	void	*write ;
} MGS00_AREA_READ_STATE ;

typedef struct _MGS00_AREA_READ_WORK {
	ACT_NODE	actor ;
	MGS00_AREA_READ_STATE state ;
	MGS00_AREA_READ_STATE *read ;
	int		timer ;
	int		cancel ;
} MGS00_AREA_READ_WORK ;

typedef struct _MGS00_AREA_WORK {
	ACT_NODE	actor ;
	MGS00_AREA_LIST	models ;
	MGS00_AREA_LIST	hzt ;
	MGS00_AREA_LIST	hz2 ;
	MGS00_AREA_LIST	lights ;
} MGS00_AREA_WORK ;

void MGS00_ResetAreaData( void ) ;
void MGS00_ResetAreaBss( void ) ;
u_long MGS00_NewAreaManager( void ) ;
void MGS00_AreaReceiveLoadComplete( void *unused,
	MGS00_AREA_RESOURCE_SET *resources ) ;
void MGS00_AreaReceiveLoadCancel( void *unused,
	MGS00_AREA_RESOURCE_SET *resources ) ;
int MGS00_AreaShowModelsCommand( void ) ;
int MGS00_AreaHideModelsCommand( void ) ;
struct _AN_MODEL *MGS00_AreaFindModel( u_int key ) ;
void MGS00_AreaRemoveHazard( MGS00_AREA_WORK *work, int key );
void MGS00_AreaRemoveModel( MGS00_AREA_WORK *work, int key );
int MGS00_AreaSetInitialCommand( void ) ;
void MGS00_AreaLoadCurrentBlocks( MGS00_AREA_LOAD_WORK *work ) ;
int MGS00_AreaIsLoaded( int area ) ;
void MGS00_AreaFillDefaultPreshade( MGS00_AREA_WORK *work ) ;
void MGS00_AreaFillPreshadeColor( MGS00_AREA_WORK *work, u_int color ) ;

#endif
