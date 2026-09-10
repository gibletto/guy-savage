#include "footstamp_segments.h"

#include <string.h>
#include "libgv.h"

MGS00_FOOTSTAMP_SEGMENT *MGS00_FootstampDeleteSegment(
	MGS00_FOOTSTAMP_WORK *work, MGS00_FOOTSTAMP_SEGMENT *segment )

{
	MGS00_FOOTSTAMP_SEGMENT *previous ;
	MGS00_FOOTSTAMP_SEGMENT *next ;

	next = segment->next ;
	if( work->activeSegments == segment ){
		work->activeSegments = next ;
	}else{
		previous = work->activeSegments ;
		next = previous->next ;
		while( next != segment ){
			if( next == NULL ){
				DBG_Printf( "ERR!! DelActFStamp()<eft_footstamp.cc>\n" ) ;
				return NULL ;
			}
			previous = next ;
			next = previous->next ;
		}
		previous->next = segment->next ;
		next = segment->next ;
	}

	segment->next = work->freeSegments ;
	work->freeSegments = segment ;
	DBG_Printf( "del act list\n" ) ;
	return next ;
}

void MGS00_FootstampUpdateSegmentMesh( MGS00_FOOTSTAMP_WORK *work )

{
	GS_MESH_PART *part ;
	MGS00_FOOTSTAMP_SEGMENT *segment ;
	MGS00_FOOTSTAMP_SEGMENT *next ;
	MGS00_FOOTSTAMP_SEGMENT *lifeSegment ;
	FVECTOR *vertex ;
	MGS00_FOOTSTAMP_ATTRIBUTE *attribute ;
	int buffer ;
	int count ;

	part = work->segmentMesh ;
	buffer = 1 - ( int )part->bufferClock ;
	part->bufferClock = ( u_int )buffer ;
	vertex = part->vertexBuf[ buffer ] ;
	attribute = ( MGS00_FOOTSTAMP_ATTRIBUTE * )part->attributeBuf[
		buffer ] ;
	segment = work->activeSegments ;
	lifeSegment = NULL ;
	count = 0 ;

	while( segment != NULL ){
		next = segment->next ;
		attribute[ 0 ].flags = 4095 ;
		attribute[ 1 ].flags = 4095 ;
		if( segment->flags & 2 ){
			attribute[ 0 ].flags = -28673 ;
			attribute[ 1 ].flags = -28673 ;
			lifeSegment = segment ;
		}

		vertex[ 0 ] = segment->point0 ;
		vertex[ 1 ] = segment->point1 ;
		attribute[ 0 ].a = ( short )lifeSegment->life ;
		attribute[ 1 ].a = ( short )lifeSegment->life ;
		vertex += 2 ;
		attribute += 2 ;
		count += 2 ;

		segment->life-- ;
		if( segment->life == 0 ){
			segment = MGS00_FootstampDeleteSegment( work, segment ) ;
		}else{
			segment = next ;
		}
	}

	while( count < work->segmentCount ){
		memset( vertex, 0, sizeof( FVECTOR ) * 2 ) ;
		attribute[ 0 ].a = 0 ;
		attribute[ 1 ].a = 0 ;
		vertex += 2 ;
		attribute += 2 ;
		count++ ;
	}
}
