#ifndef MGS00_MOTION_H
#define MGS00_MOTION_H

#include "../../system/libmt/motion_types.h"
#include "../../system/libdg/libdg.h"
#include <stddef.h>

typedef struct _MGS00_MOTION_SEQUENCE_INSTANCE
	MGS00_MOTION_SEQUENCE_INSTANCE ;

typedef int ( *MGS00_MOTION_SEQUENCE_CALLBACK )(
	MGS00_MOTION_SEQUENCE_INSTANCE *instance, int layer, void *param ) ;

struct _MGS00_MOTION_SEQUENCE_INSTANCE {
	float		time ;
	float		loopTime ;
	float		baseTick ;
	u_int		flags ;
	int		playNumber ;
	u_char		*localHeader ;
	u_char		*data ;
	MT_SAR_HEADER	*archive ;
} ;

typedef struct _MGS00_MOTION_SEQUENCE {
	u_int		flags ;
	int		instanceCount ;
	int		type ;
	MT_SAR_HEADER	*archive ;
	void		*param ;
	MGS00_MOTION_SEQUENCE_CALLBACK callback ;
	MGS00_MOTION_SEQUENCE_INSTANCE *instances ;
} MGS00_MOTION_SEQUENCE ;

typedef struct _MGS00_MOTION_INTERPOLATION_JOINT {
	short	remaining ;
	u_short	reserved02 ;
	float	time ;
	float	step ;
} MGS00_MOTION_INTERPOLATION_JOINT ;

typedef struct _MGS00_MOTION_MOVE_SEGMENT {
	FVECTOR	step ;
	u_short	*data ;
	int	bitPosition ;
	float	averageHeight ;
	u_char	xBits ;
	u_char	yBits ;
	u_char	zBits ;
	u_char	reserved1f ;
	float	interpolationTime ;
	float	time ;
	float	totalTime ;
	float	baseTick ;
} MGS00_MOTION_MOVE_SEGMENT ;

typedef struct _MGS00_MOTION_MOVE2_SEGMENT {
	FVECTOR	step ;
	FVECTOR	previous ;
	FVECTOR	previousDerivative ;
	FVECTOR	next ;
	FVECTOR	nextDerivative ;
	FVECTOR	oldPosition ;
	float	interpolationTime ;
	float	time ;
	float	inverseTime ;
	float	baseTick ;
	float	totalTime ;
	float	scale ;
	u_short	*data ;
	int	bitPosition ;
} MGS00_MOTION_MOVE2_SEGMENT ;

typedef struct _MGS00_MOTION_ROOT_SEGMENT {
	FVECTOR	step ;
	FVECTOR	previous ;
	FVECTOR	next ;
	FVECTOR	oldPosition ;
	MT_ROOT_KEY const *data ;
	int	bitPosition ;
	float	interpolationTime ;
	float	time ;
	float	inverseTime ;
	float	baseTick ;
	float	totalTime ;
	u_int	reserved5c ;
} MGS00_MOTION_ROOT_SEGMENT ;

typedef struct _MGS00_MOTION_FIX_SEGMENT {
	FVECTOR	position ;
	u_short	*data ;
	int	bitPosition ;
	int	joint ;
	int	flags ;
	float	interpolationTime ;
	float	time ;
	float	baseTick ;
	float	totalTime ;
} MGS00_MOTION_FIX_SEGMENT ;

typedef struct _MGS00_MOTION_JOINT_SEGMENT {
	FVECTOR	previous ;
	FVECTOR	previousControl ;
	FVECTOR	next ;
	FVECTOR	nextControl ;
	u_short	*data ;
	int	bitPosition ;
	float	interpolationTime ;
	float	time ;
	float	inverseTime ;
	float	baseTick ;
	float	totalTime ;
	u_int	reserved5c ;
} MGS00_MOTION_JOINT_SEGMENT ;

typedef struct _MGS00_MOTION_TRANS_SEGMENT {
	FVECTOR	position ;
	FVECTOR	previous ;
	FVECTOR	previousDerivative ;
	FVECTOR	next ;
	FVECTOR	nextDerivative ;
	float	interpolationTime ;
	float	time ;
	float	inverseTime ;
	float	baseTick ;
	float	totalTime ;
	float	scale ;
	u_short	*data ;
	int	bitPosition ;
} MGS00_MOTION_TRANS_SEGMENT ;

/* MGS00_MOTION_CHANNEL.flags. motion_play_channel() ticks a channel only
   while PLAYING is set and HELD is clear, and rewrites LOOPED and ENDING
   from scratch on every tick it does run. */
#define MGS00_MOTION_CHANNEL_LOOPED	0x00000001U	/* wrapped on this tick */
#define MGS00_MOTION_CHANNEL_HELD	0x00000002U	/* frozen on the current frame */
#define MGS00_MOTION_CHANNEL_ENDING	0x00000004U	/* last tick before the wrap */
#define MGS00_MOTION_CHANNEL_PLAYING	0x80000000U	/* a motion file is assigned */

typedef struct _MGS00_MOTION_CHANNEL {
	int	motionNumber ;
	MT_MAR_HEADER *archive ;
	MT3_FILE_HEADER *file ;
	u_short	*data ;
	u_long64 mask ;
	u_long64 mergeMask ;
	u_int	flags ;
	int	time ;
	int	loop ;
	int	lastCheckTime ;
	float	totalTime ;
	float	motionTick ;
	float	playTime ;
	float	playTick ;
	float	inverseTotalTime ;
	u_int	motionResourceId ;
	u_int	quaternionMask[ 2 ] ;
	MGS00_MOTION_MOVE_SEGMENT	*move ;
	MGS00_MOTION_MOVE2_SEGMENT	*move2 ;
	MGS00_MOTION_ROOT_SEGMENT	*root ;
	MGS00_MOTION_FIX_SEGMENT	*fix ;
	MGS00_MOTION_JOINT_SEGMENT	*joints ;
	void	*turn ;
	MGS00_MOTION_TRANS_SEGMENT	*translation ;
	FVECTOR	*rotations ;
} MGS00_MOTION_CHANNEL ;

typedef struct _MGS00_MOTION {
	MT_MAR_HEADER	*archive ;
	MGS00_MOTION_CHANNEL *channels ;
	int		channelCount ;
	int		jointCount ;
	u_int		flags ;
	int		interpolationCount ;
	float		interpolationTime ;
	float		interpolationStep ;
	MGS00_MOTION_INTERPOLATION_JOINT	*interpolationWork ;
	u_char		reserved24[ 0x0c ] ;
	u_long64	interpolationMask ;
	u_long64	adjustmentMask ;
	FVECTOR		*rotations ;
	FVECTOR		*adjustments ;
	FVECTOR		*absoluteRotations ;
	FVECTOR		*oldAbsoluteRotations ;
	FVECTOR		*translations ;
	FVECTOR		*oldTranslations ;
	float		oldRootHeight ;
	float		rootHeight ;
	MGS00_MOTION_SEQUENCE *sequence ;
	int		mapName ;
	int		hazardType ;
	int		segmentType ;
	signed char	sequenceTable ;
	u_char		reserved71[ 3 ] ;
	int		rotationCorrection ;
	int		moveChannel ;
	int		moveLayer ;
	u_char		reserved80[ 0x10 ] ;
	FVECTOR		step ;
} MGS00_MOTION ;

typedef char mgs00_motion_layout_check[
	sizeof( MGS00_MOTION_CHANNEL ) == 0x40 + 12 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, flags ) == 0x10 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, totalTime ) == 0x20 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, playTime ) == 0x28 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, playTick ) == 0x2c + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, move ) == 0x40 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, rotations ) == 0x40 + 11 * sizeof( void * ) &&
	sizeof( MGS00_MOTION ) == 0x70 + 12 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, interpolationWork ) == 0x18 + 2 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, rootHeight ) == 0x34 + 10 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, sequence ) == 0x38 + 10 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, sequenceTable ) == 0x44 + 11 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, step ) == 0x60 + 12 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_INTERPOLATION_JOINT ) == 0x0c &&
	sizeof( MGS00_MOTION_MOVE_SEGMENT ) == 0x20 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_MOVE2_SEGMENT ) == 0x70 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_ROOT_SEGMENT ) == 0x50 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_FIX_SEGMENT ) == 0x20 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_JOINT_SEGMENT ) == 0x50 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_TRANS_SEGMENT ) == 0x60 + 4 * sizeof( void * ) ? 1 : -1 ] ;

#ifdef __cplusplus
extern "C" {
#endif

MGS00_MOTION *MGS00_MotionCreate( AN_MODEL *model, int channelCount,
	u_int motionId, u_int flags ) ;
void MGS00_MotionDestroy( MGS00_MOTION *motion ) ;
void MGS00_MotionApply( MGS00_MOTION *motion, AN_MODEL *model ) ;
void MGS00_MotionAdvance( MGS00_MOTION *motion, AN_MODEL *model ) ;
void MGS00_MotionSync( MGS00_MOTION *motion, AN_MODEL *model ) ;
void MGS00_MotionSetSpeed( float speed, MGS00_MOTION *motion ) ;
void MGS00_MotionSetChannelSpeed( float speed, MGS00_MOTION *motion,
	int channelIndex ) ;
void MGS00_MotionSetAction( MGS00_MOTION *motion, int channel,
	int action, int startFrame, u_long mask ) ;
void MGS00_MotionSetInterpolation( MGS00_MOTION *motion,
	int duration, u_long mask, int channel ) ;
void MGS00_MotionQuatSlerp( FVECTOR *result, FVECTOR *previous,
	FVECTOR *next, float time ) ;
int MGS00_MotionSetChannelData( MGS00_MOTION_CHANNEL *channel,
	MT3_FILE_HEADER *file, int startTime ) ;
int MGS00_MotionInitSequenceInstance( MGS00_MOTION_SEQUENCE *sequence,
	int index, u_int motionResourceId ) ;
float MGS00_MotionGetBaseHeight( MGS00_MOTION *motion, int channel ) ;
float MGS00_MotionFloat16( u_short value ) ;
void MGS00_MotionPlayMove( MGS00_MOTION_CHANNEL *channel, int end ) ;
void MGS00_MotionPlayMove2( MGS00_MOTION_CHANNEL *channel, int end ) ;
void MGS00_MotionPlayRoot( MGS00_MOTION_CHANNEL *channel, int end ) ;
void MGS00_MotionPlayFix( MGS00_MOTION_CHANNEL *channel, int end ) ;
void MGS00_MotionPlayTranslations( MGS00_MOTION_CHANNEL *channel, int end ) ;
void MGS00_MotionPlayJoints( MGS00_MOTION_CHANNEL *channel, int end ) ;

#ifdef __cplusplus
}
#endif

#endif
