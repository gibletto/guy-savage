#ifndef __MGS00_PLAYER_PARTICLES_H__
#define __MGS00_PLAYER_PARTICLES_H__

#include "player.h"

/* Sizes, flags and vertex attributes for the particle actors the player
   spawns: fog puffs, model-particle strips, the ooze-blood overlay and the
   blood waves and drops. */

#define MGS00_PLAYER_FOG_GROUP_COUNT	16
#define MGS00_PLAYER_FOG_PARTICLE_COUNT	16
#define MGS00_PLAYER_FOG_BONE_COUNT	23
#define MGS00_PLAYER_FOG_MESH_FLAGS	0x000a0005U
#define MGS00_PLAYER_FOG_PACKET_WORD	72ULL
#define MGS00_PLAYER_FOG_EMISSION_FRAMES	11
#define MGS00_PLAYER_FOG_TEX_SCALE	4096.0F
#define MGS00_PLAYER_FOG_FAST_SCALE	24.0F
#define MGS00_PLAYER_FOG_NORMAL_SCALE	6.0F
#define MGS00_PLAYER_FOG_ROTATION_RATE	1.0471976F
#define MGS00_PLAYER_FOG_PHASE_RATE	0.02617994F
#define MGS00_PLAYER_FOG_ALPHA_RATE	1.9692308F
#define MGS00_PLAYER_FOG_ALPHA_INDEX_RATE	0.00390625F
#define MGS00_PLAYER_FOG_CAMERA_OFFSET	100.0F

#define MGS00_OOZE_BLOOD_MODEL_FLAG	0x20000000U
#define MGS00_OOZE_BLOOD_MESH_TYPE_MASK	0x0000000f
#define MGS00_OOZE_BLOOD_MESH_TYPE_A	0
#define MGS00_OOZE_BLOOD_MESH_TYPE_B	1
#define MGS00_OOZE_BLOOD_VERTEX_BLOCK	0x800
#define MGS00_OOZE_BLOOD_MATRIX_LIMIT	64
#define MGS00_OOZE_BLOOD_INDEX_MASK	0x7fff
#define MGS00_OOZE_BLOOD_WEIGHT_SCALE	( 1.0F / 128.0F )
#define MGS00_OOZE_BLOOD_CLEAR_LIMIT	0.0625F
#define MGS00_OOZE_BLOOD_SIGNAL_SCALE	( 1.0F / 4096.0F )
#define MGS00_OOZE_BLOOD_DEFAULT_COLOR	0x80808080U

#define MGS00_PLAYER_MODEL_PARTICLE_COUNT	32
#define MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT	28
#define MGS00_PLAYER_MODEL_PARTICLE_CURVE_COUNT	7
#define MGS00_PLAYER_MODEL_PARTICLE_MESH_COUNT	64
#define MGS00_PLAYER_MODEL_PARTICLE_UV_STEP	0.03225806F
#define MGS00_PLAYER_MODEL_PARTICLE_DAMPING	0.98F
#define MGS00_PLAYER_TARGET_FAR_DISTANCE_SQ	4000000.0F
#define MGS00_PLAYER_TARGET_ALIGNMENT		0.8660254F

#define MGS00_BLOOD_WAVE_MESH_FLAGS	0x000f0002U
#define MGS00_BLOOD_WAVE_HIDE		0x00003000U
#define MGS00_BLOOD_WAVE_GRAVITY	3.0F
#define MGS00_BLOOD_WAVE_DAMPING	0.98F
#define MGS00_BLOOD_WAVE_HIT_SPEED	10.0F
#define MGS00_BLOOD_WAVE_DECAL_RADIUS	140.0F
#define MGS00_BLOOD_WAVE_SCREEN_RANGE_SQ	1000000.0F
#define MGS00_BLOOD_WAVE_PROJECT_SCALE	0.256F
#define MGS00_BLOOD_WAVE_DROP_RADIUS	100.0F
#define MGS00_BLOOD_WAVE_FACE_LENGTH	80.0F
#define MGS00_BLOOD_WAVE_SEGMENT_LIMIT_SQ	25600.0F
#define MGS00_BLOOD_WAVE_SEGMENT_LENGTH	160.0F
#define MGS00_BLOOD_WAVE_INTERPOLATION	0.3F
#define MGS00_BLOOD_WAVE_DEFAULT_TEXTURE	"blood_03_alp"
#define MGS00_BLOOD_WAVE_SOUND		0x1a10c8

#define MGS00_BLOOD_DROP_MESH_FLAGS	0x008a0002U
#define MGS00_BLOOD_DROP_HIDE		0x00003000U
#define MGS00_BLOOD_DROP_END_FRAME	400
#define MGS00_BLOOD_DROP_PACKET_WORD	68ULL
#define MGS00_BLOOD_DROP_TEXTURE	"blood_18_alp"
#define MGS00_BLOOD_DROP_ALPHA		128.0F
#define MGS00_BLOOD_DROP_FADE_BIAS	0.32F
#define MGS00_BLOOD_DROP_SMALL_FALL	0.2F
#define MGS00_BLOOD_DROP_LARGE_FALL	0.5F
#define MGS00_BLOOD_DROP_LARGE_CHANCE	3U
#define MGS00_BLOOD_DROP_LARGE_RANGE	30.0F
#define MGS00_BLOOD_DROP_SMALL_RANGE	300.0F
#define MGS00_BLOOD_DROP_LARGE_SIZE	100.0F
#define MGS00_BLOOD_DROP_SMALL_SIZE	10.0F
#define MGS00_BLOOD_DROP_DEPTH		51.0F
#define MGS00_BLOOD_DROP_VIEW_HEIGHT	224.0F
#define MGS00_BLOOD_DROP_VIEW_SCALE	39.808205F
#define MGS00_BLOOD_DROP_PROJECTION_RATE	( 1.0F / 256.0F )
#define MGS00_BLOOD_DROP_VELOCITY_RATE	0.9F
#define MGS00_BLOOD_DROP_UNUSED_RATE	0.88F

typedef struct _MGS00_PLAYER_MODEL_PARTICLE_ATTRIBUTE {
	short	r ;
	short	g ;
	short	b ;
	short	a ;
	short	u ;
	short	v ;
	short	width ;
	short	height ;
} MGS00_PLAYER_MODEL_PARTICLE_ATTRIBUTE ;

typedef struct _MGS00_PLAYER_MODEL_PARTICLE {
	 	ACT_NODE	actor ;
	 	GS_MESH_PART	*part ;
	 	u_int		reserved044 ;
	 	int		reserved048 ;
	 	int		reserved04c ;
	 	FVECTOR		randomOffset ;
	 	FVECTOR		positionHistory[
			MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT ] ;
	 	FVECTOR		velocityHistory[
			MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT ] ;
	 	FVECTOR const	*position ;
	 	FVECTOR const	*origin ;
	 	u_char		reserved3e8[ 8 ] ;
	 	FVECTOR		currentPosition ;
	 	FVECTOR		currentOrigin ;
	 	FVECTOR		reserved410 ;
	 	float		width ;
	 	u_int		reserved424 ;
	 	int		startIndex ;
	 	int		life ;
	 	int		positionCount ;
	 	u_char		reserved434[ 0x0c ] ;
} MGS00_PLAYER_MODEL_PARTICLE ;

typedef struct _MGS00_BLOOD_ATTRIBUTE {
	short	r ;
	short	g ;
	short	b ;
	short	a ;
	short	u ;
	short	v ;
	short	q ;
	short	adc ;
} MGS00_BLOOD_ATTRIBUTE ;

typedef struct _MGS00_BLOOD_WAVE_STATE {
	u_int	frame ;
} MGS00_BLOOD_WAVE_STATE ;

typedef struct _MGS00_BLOOD_WAVE {
	ACT_NODE		actor ;
	FVECTOR		velocity ;
	FVECTOR		position ;
	FVECTOR		direction ;
	MGS00_BLOOD_WAVE_STATE	*state ;
	GS_MESH_PART		*part ;
	int			mode ;
} MGS00_BLOOD_WAVE ;

typedef struct _MGS00_BLOOD_DROP {
	ACT_NODE	actor ;
	GS_MESH_PART	*part ;
	int		frame ;
	int		count ;
	float		*alpha ;
} MGS00_BLOOD_DROP ;

typedef char mgs00_player_model_particle_layout_check[
	sizeof( MGS00_PLAYER_MODEL_PARTICLE ) == 0x400 + 16 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_PARTICLE, part ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_PARTICLE, positionHistory ) == 0x30 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_PARTICLE, velocityHistory ) == 0x1f0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_PARTICLE, position ) == 0x3b0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_PARTICLE, width ) == 0x3e0 + 16 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_PARTICLE, life ) == 0x3ec + 16 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_PARTICLE, positionCount ) == 0x3f0 + 16 * sizeof( void * ) &&
	sizeof( MGS00_PLAYER_MODEL_PARTICLE_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;

typedef char mgs00_blood_wave_layout_check[
	sizeof( MGS00_BLOOD_ATTRIBUTE ) == 0x10 &&
	sizeof( MGS00_BLOOD_WAVE ) == 0x40 + 16 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_WAVE, velocity ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_WAVE, position ) == 0x20 + 12 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_WAVE, direction ) == 0x30 + 12 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_WAVE, state ) == 0x40 + 12 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_WAVE, part ) == 0x40 + 13 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_WAVE, mode ) == 0x40 + 14 * sizeof( void * ) ? 1 : -1 ] ;

typedef char mgs00_blood_drop_layout_check[
	sizeof( MGS00_BLOOD_DROP ) == 0x20 + 12 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_DROP, part ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_DROP, frame ) == 0x18 + 11 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_DROP, count ) == 0x1c + 11 * sizeof( void * ) &&
	offsetof( MGS00_BLOOD_DROP, alpha ) == 0x20 + 11 * sizeof( void * ) ? 1 : -1 ] ;

typedef char mgs00_player_fog_attribute_layout_check[
	sizeof( MGS00_PLAYER_FOG_ATTRIBUTE ) == 0x20 &&
	offsetof( MGS00_PLAYER_FOG_ATTRIBUTE, scaleX ) == 0x10 &&
	offsetof( MGS00_PLAYER_FOG_ATTRIBUTE, u1 ) == 0x18 ? 1 : -1 ] ;

typedef char mgs00_player_fog_group_layout_check[
	sizeof( MGS00_PLAYER_FOG_GROUP ) == 0x1d0 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FOG_GROUP, scale ) == sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FOG_GROUP, angle ) == 0x40 + sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FOG_GROUP, velocity ) == 0x80 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FOG_GROUP, alpha ) == 0x180 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FOG_GROUP, count ) == 0x1c0 + 4 * sizeof( void * ) ? 1 : -1 ] ;

typedef char mgs00_player_fog_layout_check[
	sizeof( MGS00_PLAYER_FOG ) == 0x1d20 + 80 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FOG, frame ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FOG, group ) == 0x20 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FOG, emissionFrame ) == 0x1d20 + 76 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FOG, source ) == 0x1d20 + 77 * sizeof( void * ) ? 1 : -1 ] ;

typedef char mgs00_player_ooze_blood_layout_check[
	offsetof( MGS00_PLAYER_OOZE_BLOOD, model ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_OOZE_BLOOD, cvd ) == 0x18 + 11 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_OOZE_BLOOD, color ) == 0x18 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_OOZE_BLOOD, colors ) == 0x18 + 13 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_OOZE_BLOOD, weights ) == 0x18 + 14 * sizeof( void * ) ? 1 : -1 ] ;

typedef char mgs00_ooze_blood_pack_layout_check[
	sizeof( AN_MESH_PACKET ) == 0x8 + 6 * sizeof( void * ) &&
	offsetof( AN_MESH_PACKET, vertexCount ) == 0x04 &&
	sizeof( AN_SKIN_PACKET ) == 0x10 + 4 * sizeof( void * ) &&
	offsetof( AN_SKIN_PACKET, vertexCount ) == 0x0c ? 1 : -1 ] ;

#endif
