#ifndef __MGS00_JOHN_REACTION_EFFECTS_H__
#define __MGS00_JOHN_REACTION_EFFECTS_H__

#include "John.h"

#include "John_reaction_projection.h"

#include <stddef.h>

typedef struct _MGS00_REACTION_UNIT_BINDING {
	AN_MODEL_UNIT *unit ;
	u_char *stream[ 2 ] ;
	u_char *previousStream ;
	u_short previousPhase ;
	u_short previousCopies ;
} MGS00_REACTION_UNIT_BINDING ;

typedef struct _MGS00_REACTION_BINDING {
	u_char		*stream[ 2 ] ;
	AN_MODEL	*model ;
	int		partIndex ;
	int		streamIndex ;
	u_short		phase ;
	u_short		copyCount ;
	MGS00_REACTION_UNIT_BINDING *units ;
	int unitCount ;
	u_int previousModelFlag ;
	struct _MGS00_REACTION_BINDING *next ;
} MGS00_REACTION_BINDING ;

MGS00_REACTION_BINDING *MGS00_ReactionBindingCreate( AN_MODEL *model,
	AN_CVD const *definition, int entryId, u_int flags ) ;
void MGS00_ReactionBindingUpdate( MGS00_REACTION_BINDING *binding ) ;

void MGS00_ReactionBindingRefresh( MGS00_REACTION_BINDING *binding ) ;
void MGS00_ReactionBindingRelease( MGS00_REACTION_BINDING *binding ) ;

int MGS00_CharacterProbeDirection( float radius,
	MGS00_CHARACTER *character, FVECTOR const *direction, int airborne ) ;

int MGS00_JohnTryFatalEffect( float probability, MGS00_JOHN *john ) ;

int MGS00_JohnSetHeadEffectState( MGS00_JOHN *john ) ;

u_long MGS00_NewJohnHeadEffect( AN_MODEL *model, u_int modelId,
	int duration, u_int targetPartCode, FVECTOR const *direction,
	FVECTOR const *minimum, FVECTOR const *maximum, float scale, float range,
	u_char kind, u_char priority ) ;
u_long MGS00_NewJohnAction11Debris( FMATRIX const *matrix,
	FVECTOR const *position, FVECTOR const *direction ) ;

u_long MGS00_NewJohnAction11Cloud( float scale, FVECTOR const *position,
	int count, int life ) ;
u_long MGS00_NewJohnAction11Spray( float scale, FVECTOR const *position,
	FMATRIX const *matrix, int life, u_int color, u_int textureId ) ;

u_long MGS00_NewJohnAction11Pulse( float scale, FMATRIX const *matrix,
	int count, u_int color ) ;

void MGS00_InitializeReactionEffectSystem( void ) ;
void MGS00_EnsureReactionEffectSystem( void ) ;
void MGS00_ResetReactionGeometry( void ) ;

int MGS00_InitJohnReactionDistanceEffect( float distance, void *work,
	FVECTOR const *position, int count, int life ) ;

u_long MGS00_NewJohnReactionJointModel( AN_MODEL *model, u_int modelId,
	int duration, int joint, FMATRIX *source, FMATRIX *rotation ) ;

u_long MGS00_NewJohnSeverReactionJoint( AN_MODEL *model, u_int modelId,
	FVECTOR const *start, FVECTOR const *end, FVECTOR const *direction,
	int duration, int joint, float scale ) ;

u_long MGS00_NewJohnSeverReaction( AN_MODEL *model, u_int modelId,
	FVECTOR const *start, FVECTOR const *end, FVECTOR const *direction,
	int count, float scale ) ;

u_long MGS00_NewReactionParticle( float scale, FMATRIX const *matrix,
	FVECTOR const *position, FVECTOR const *velocity, int mode,
	int enabled ) ;
u_long MGS00_NewJohnReactionScatter( float radius, float range,
	FVECTOR const *jointPosition, int count, FMATRIX const *sourceMatrix,
	FVECTOR const *modeOffset,
	FVECTOR const *offset, int index, int enabled ) ;

#endif
