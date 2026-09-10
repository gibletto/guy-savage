#include <string.h>
#include <math.h>

#include "mgs_type.h"
#include "libhzx.h"
#include "trap_data.h"
#include "../libgcl/libgcl.h"
#include "libmt.h"


#define HZD_EVT_MSG_ENTER	0x00670d6bU
#define HZD_EVT_MSG_LEAVE	0x0061d56bU
#define HZD_EVT_MSG_INSIDE	0x0054a56bU

static HZD_TRAP_RESOURCE *CurrentTrapResource;
static u_long64 RegistryGeneration=1;
static u_long64 DispatchGeneration=1;

static void ClearTrapListeners(HZD_TRAP_RESOURCE *resource,int enable)
{
	u_int index;
	if(resource==NULL)return;
	for(index=0;index<resource->registry.n_trap;++index){
		resource->registry.trap[index].listeners=NULL;
		if(enable)resource->registry.trap[index].flags&=~HZD_HAZ_DISABLED;
	}
	resource->listenerCount=0;
	memset(resource->listeners,0,sizeof(resource->listeners));
}

void HZD_SelectTrapResource(HZD_TRAP_RESOURCE *resource)
{
	HZD_TRAP_RESOURCE *previous=CurrentTrapResource;
	if(previous==resource)return;
	HZD_RetainTrapResource(resource);
	ClearTrapListeners(previous,FALSE);
	CurrentTrapResource=resource;
	++RegistryGeneration;
	++DispatchGeneration;
	HZD_ReleaseTrapResource(previous);
}

static void SyncHazardEntity(HZD_EVT *entity)
{
	if(entity->registryGeneration==RegistryGeneration)return;
	entity->n_inside=0;
	memset(entity->inside,0,sizeof(entity->inside));
	entity->registryGeneration=RegistryGeneration;
}

static	int		point_in_hazard_vol( HZD_HAZARD_VOL *vol, FVECTOR *pos ) ;
static	void	hazard_overlap_pass( HZD_EVT *entity, FVECTOR *pos, HZD_HAZARD_VOL *records, u_short count ) ;

static __attribute__(( noinline, noclone, noipa )) float col_hazard_sqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

static inline __attribute__(( always_inline )) float col_hazard_div( float numerator, float denominator )
{
	return numerator / denominator ;
}

void	COL_CheckHazardOverlap( HZD_EVT *entity )
{
	HZD_TRAP_RESOURCE *resource=CurrentTrapResource;
	SyncHazardEntity(entity);
	if(resource==NULL || resource->registry.trap==NULL)return;
	HZD_RetainTrapResource(resource);
	hazard_overlap_pass(entity,&entity->xform->row[3],resource->registry.trap,resource->registry.n_trap);
	SyncHazardEntity(entity);
	HZD_ReleaseTrapResource(resource);
}

void	COL_SweepHazardOverlap( float stepSize, HZD_EVT *entity, FVECTOR *position )
{
	FMATRIX	*matrix ;
	FVECTOR	curPos ;
	FVECTOR	step ;
	FVECTOR	testPos ;
	float	dist, invSteps ;
	int		nsteps, i ;
	HZD_TRAP_RESOURCE *resource=CurrentTrapResource;
	u_long64 generation=DispatchGeneration;

	SyncHazardEntity(entity);
	if(resource==NULL || resource->registry.trap==NULL)return;
	HZD_RetainTrapResource(resource);

	matrix = entity->xform ;
	curPos.vx = matrix->m[ 3 ][ 0 ] ;
	curPos.vy = matrix->m[ 3 ][ 1 ] ;
	curPos.vz = matrix->m[ 3 ][ 2 ] ;

	dist = col_hazard_sqrt( ( position->vx - curPos.vx ) * ( position->vx - curPos.vx )
	                      + ( position->vy - curPos.vy ) * ( position->vy - curPos.vy )
	                      + ( position->vz - curPos.vz ) * ( position->vz - curPos.vz ) ) ;
	nsteps = ( int )( col_hazard_div( dist, stepSize ) + 1.0f ) ;

	invSteps = col_hazard_div( 1.0f, ( float )nsteps ) ;
	step.vx = ( curPos.vx - position->vx ) * invSteps ;
	step.vy = ( curPos.vy - position->vy ) * invSteps ;
	step.vz = ( curPos.vz - position->vz ) * invSteps ;

	testPos = *position ;
	for( i = 0 ; i < nsteps ; i ++ ){
		testPos.vx += step.vx ;
		testPos.vy += step.vy ;
		testPos.vz += step.vz ;
		hazard_overlap_pass( entity, &testPos, resource->registry.trap, resource->registry.n_trap ) ;
		if(generation!=DispatchGeneration)break;
	}
	SyncHazardEntity(entity);
	HZD_ReleaseTrapResource(resource);
}

void	COL_NotifyHazardEvent( HZD_LISTENER *listener, HZD_EVT *entity, u_int eventType )
{
	GCL_ARGS	args ;
	GCL_WORD	scriptArgs[ 2 ] ;

	if( entity->chara != listener->id ) return ;
	if( ( eventType & listener->mask ) == 0 ) return ;

	scriptArgs[ 0 ] = entity->chara ;
	switch( eventType ){
	case HZD_EVT_ENTER  : scriptArgs[ 1 ] = HZD_EVT_MSG_ENTER ;  break ;
	case HZD_EVT_LEAVE  : scriptArgs[ 1 ] = HZD_EVT_MSG_LEAVE ;  break ;
	case HZD_EVT_INSIDE : scriptArgs[ 1 ] = HZD_EVT_MSG_INSIDE ; break ;
	default: return ;
	}

	args.argc = 2 ;
	args.argv = scriptArgs ;
	GCL_ExecBlock( listener->script, &args ) ;
}

void	COL_DispatchHazardEvent( HZD_HAZARD_VOL *record, HZD_EVT *entity, u_int eventType )
{
	HZD_LISTENER	*listener ;
	u_long64 generation=DispatchGeneration;

	for( listener = record->listeners ; listener != NULL ; listener = listener->next ){
		COL_NotifyHazardEvent( listener, entity, eventType ) ;
		if(generation!=DispatchGeneration)return;
	}
}

void	COL_InitHazardListener( HZD_LISTENER *listener, u_int id, u_int unused, u_int mask, u_char *script )
{
	listener->id = id ;
	listener->unused = unused ;
	listener->mask = mask ;
	listener->script = script ;
	listener->owner = NULL ;
	listener->next = NULL ;
}

int COL_RegisterHazardListener( int name, HZD_LISTENER const *listener )
{
	HZD_HAZARD_VOL *volume ;
	HZD_LISTENER *entry ;
	int i, count = 0 ;
	HZD_TRAP_RESOURCE *resource=CurrentTrapResource;
	if( listener == NULL ) return -1 ;
	if( resource == NULL ) return 0 ;
	volume = resource->registry.trap ;
	if( volume == NULL && resource->registry.n_trap != 0 ) return -1 ;
	for( i = 0; i < resource->registry.n_trap; i++ ){
		count += volume[ i ].geometry->name_hash == name ;
	}
	if( count > HZD_MAX_LISTENERS - resource->listenerCount ) return -1 ;
	for( i = 0; i < resource->registry.n_trap; i++ ){
		if( volume[ i ].geometry->name_hash != name ) continue ;
		entry = &resource->listeners[ resource->listenerCount++ ] ;
		*entry = *listener ;
		entry->owner = &volume[ i ] ;
		entry->next = volume[ i ].listeners ;
		volume[ i ].listeners = entry ;
	}
	return 0 ;
}

void COL_ResetHazardListeners( void )
{
	ClearTrapListeners(CurrentTrapResource,TRUE);
	++DispatchGeneration;
}

void	COL_SetMoverMatrix( HZD_TRAP_INST *plane, FMATRIX *matrix )
{
	FMATRIX	*local ;
	u_int	oldFlags, shape ;

	local = &plane->world ;
	oldFlags = plane->transformFlags ;

	if( matrix != local ) *local = *matrix ;

	MT_InversMatrix( &plane->inverse, matrix ) ;

	plane->transformFlags &= ~7 ;

	if( matrix->m[ 0 ][ 0 ] == 1.0f && matrix->m[ 0 ][ 1 ] == 0.0f && matrix->m[ 0 ][ 2 ] == 0.0f &&
	    matrix->m[ 1 ][ 0 ] == 0.0f && matrix->m[ 1 ][ 1 ] == 1.0f && matrix->m[ 1 ][ 2 ] == 0.0f &&
	    matrix->m[ 2 ][ 0 ] == 0.0f && matrix->m[ 2 ][ 1 ] == 0.0f && matrix->m[ 2 ][ 2 ] == 1.0f ){
		if( matrix->m[ 3 ][ 0 ] == 0.0f && matrix->m[ 3 ][ 1 ] == 0.0f && matrix->m[ 3 ][ 2 ] == 0.0f ){
			shape = HZD_DYNPLANE_XFORM_IDENTITY ;
		} else {
			shape = HZD_DYNPLANE_XFORM_TRANSLATE ;
		}
	} else {
		shape = HZD_DYNPLANE_XFORM_GENERAL ;
	}

	plane->transformFlags |= shape ;
	oldFlags |= plane->transformFlags ;

	if( oldFlags & HZD_DYNPLANE_XFORM_TRANSLATE ){
		COL_DispatchPlaneCallbacks( plane, 1, NULL ) ;
	} else if( oldFlags & HZD_DYNPLANE_XFORM_GENERAL ){
		COL_DispatchPlaneCallbacks( plane, 2, NULL ) ;
	}
}

void	COL_TranslateMover( HZD_TRAP_INST *plane, FVECTOR *delta )
{
	plane->transformFlags = ( plane->transformFlags & ~7 ) | HZD_DYNPLANE_XFORM_TRANSLATE ;

	plane->world.row[ 3 ].vx += delta->vx ;
	plane->world.row[ 3 ].vy += delta->vy ;
	plane->world.row[ 3 ].vz += delta->vz ;

	if( delta->vx * delta->vx + delta->vy * delta->vy + delta->vz * delta->vz > 0.0f ){
		COL_DispatchPlaneCallbacks( plane, 1, NULL ) ;
	}
}

static	int	point_in_hazard_vol( HZD_HAZARD_VOL *vol, FVECTOR *pos )
{
	float	dx, dy, dz, r ;

	switch( vol->flags & HZD_HAZ_SHAPE_MASK ){
	case HZD_HAZ_SHAPE_BOX :
		if( pos->vx < vol->geometry->bmin.vx || pos->vy < vol->geometry->bmin.vy || pos->vz < vol->geometry->bmin.vz ) return FALSE ;
		if( pos->vx > vol->geometry->bmax.vx || pos->vy > vol->geometry->bmax.vy || pos->vz > vol->geometry->bmax.vz ) return FALSE ;
		return TRUE ;

	case HZD_HAZ_SHAPE_SPHERE :
		dx = vol->geometry->bmin.vx - pos->vx ;
		dy = vol->geometry->bmin.vy - pos->vy ;
		dz = vol->geometry->bmin.vz - pos->vz ;
		r  = vol->geometry->bmax.vx ;
		return ( dx * dx + dy * dy + dz * dz < r * r ) ? TRUE : FALSE ;
	}
	return FALSE ;
}

static	void	hazard_overlap_pass( HZD_EVT *entity, FVECTOR *pos, HZD_HAZARD_VOL *records, u_short count )
{
	HZD_HAZARD_VOL	*prevInside[ HZD_MAX_OVERLAPS ] ;
	HZD_HAZARD_VOL	*record ;
	u_short			i ;
	int				matched, j, insideCount = 0 ;
	u_long64 generation=DispatchGeneration;

	for( i = 0; i < count; i++ ){
		record = &records[ i ] ;
		if( record->flags & HZD_HAZ_DISABLED ) continue ;
		if( !point_in_hazard_vol( record, pos ) ) continue ;
		if( insideCount == HZD_MAX_OVERLAPS ) return ;
		insideCount++ ;
	}

	memcpy( prevInside, entity->inside, sizeof( prevInside ) ) ;
	entity->n_inside = 0 ;
	memset( entity->inside, 0, sizeof( entity->inside ) ) ;

	for( i = 0 ; i < count ; i++ ){
		record = &records[ i ] ;
		if( record->flags & HZD_HAZ_DISABLED ) continue ;
		if( !point_in_hazard_vol( record, pos ) ) continue ;
		if( entity->n_inside == HZD_MAX_OVERLAPS ) continue ;

		entity->inside[ entity->n_inside ] = record ;
		entity->n_inside ++ ;

		matched = FALSE ;
		for( j = 0 ; j < HZD_MAX_OVERLAPS ; j ++ ){
			if( prevInside[ j ] == record ){
				prevInside[ j ] = NULL ;
				COL_DispatchHazardEvent( record, entity, HZD_EVT_INSIDE ) ;
				if(generation!=DispatchGeneration)return;
				matched = TRUE ;
				break ;
			}
		}
		if( !matched ) COL_DispatchHazardEvent( record, entity, HZD_EVT_ENTER ) ;
		if(generation!=DispatchGeneration)return;
	}

	for( j = 0 ; j < HZD_MAX_OVERLAPS ; j ++ ){
		if( prevInside[ j ] != NULL ) COL_DispatchHazardEvent( prevInside[ j ], entity, HZD_EVT_LEAVE ) ;
		if(generation!=DispatchGeneration)return;
	}
}
