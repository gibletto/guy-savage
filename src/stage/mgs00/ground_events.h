#ifndef MGS00_GROUND_EVENTS_H
#define MGS00_GROUND_EVENTS_H

#include "../../include/mgs_type.h"

#define MGS00_GROUND_EVENT_CAPACITY 128
#define MGS00_GROUND_EVENT_ATTACH 1
#define MGS00_GROUND_EVENT_SAME 2
#define MGS00_GROUND_EVENT_DETACH 3

typedef struct _MGS00_GROUND_EVENT {
	void const *owner ;
	int classId ;
	int event ;
	int groupCount ;
} MGS00_GROUND_EVENT ;

u_long MGS00_NewGroundEventManager( void ) ;
int MGS00_NotifyGroundOwner( void const *owner, signed char classId, int event ) ;
int MGS00_FindGroundOwnerEvent( void const *owner, MGS00_GROUND_EVENT const **event ) ;

#endif
