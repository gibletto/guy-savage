/* The motion channel: decodes a character's bit-packed keyframe stream into
   joint quaternions and root translation, blends the layers a character has
   running and steps them each frame.  Nothing here knows about the player. */

#include "motion_workspace.h"
#include "motion_sequence.h"
#include "motion.h"
#include "character_common.h"
#include "stage_math.h"
#include "../../include/packed_math.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include "mgs_mathf.h"
#include <limits.h>
#include <stddef.h>
#include <string.h>

int MGS00_MotionInitSequenceInstance( MGS00_MOTION_SEQUENCE *sequence,
	int index, u_int motionResourceId )
{
	MGS00_MOTION_SEQUENCE_INSTANCE	*instance ;
	MT_SAR_HEADER			*archive ;

	if( sequence == NULL || sequence->instanceCount > MGS00_MOTION_MAX_LAYERS ||
		index < 0 || index >= sequence->instanceCount ) return 0 ;
	archive = MT_GetSequenceArchive( motionResourceId ) ;
	if( archive == NULL ) return 0 ;

	instance = &sequence->instances[index] ;
	if( index == 0 ){
		sequence->archive = archive ;
		if( archive->format_id == 0x000154f6 ){
			sequence->type = 1 ;
		}
	}
	instance->archive = archive ;
	instance->baseTick = 5.0F ;
	return 1 ;
}

static MGS00_MOTION_SEQUENCE *motion_init_sequence( int channelCount,
	u_int motionResourceId, int flags )
{
	MGS00_MOTION_SEQUENCE		*sequence ;
	MGS00_MOTION_SEQUENCE_INSTANCE	*instance ;
	MT_SAR_HEADER			*archive ;
	int				size, i ;

	( void )flags ;

	if( channelCount <= 0 || channelCount > MGS00_MOTION_MAX_LAYERS ) return NULL ;
	archive = MT_GetSequenceArchive( motionResourceId ) ;
	if( archive == NULL ) return NULL ;

	size = sizeof(*sequence) +
		channelCount * sizeof( MGS00_MOTION_SEQUENCE_INSTANCE ) ;
	sequence = ( MGS00_MOTION_SEQUENCE * )MEM_Alloc( size, 2, 16 ) ;
	if( sequence == NULL ) return NULL ;
	memset( sequence, 0, size ) ;
	sequence->instances = (MGS00_MOTION_SEQUENCE_INSTANCE *)(sequence + 1);

	sequence->archive = archive ;
	sequence->instanceCount = channelCount ;
	instance = sequence->instances ;
	for( i = 0 ; i < channelCount ; i++, instance++ ){
		instance->archive = archive ;
	}
	if( archive->format_id == 0x000154f6 ){
		sequence->type = 1 ;
	}
	instance = sequence->instances ;
	for( i = 0 ; i < channelCount ; i++, instance++ ){
		instance->baseTick = 5.0F ;
	}
	return sequence ;
}

static MGS00_MOTION *motion_create_control( AN_MODEL *model,
	int channelCount, u_int motionResourceId,
	u_int flags )
{
	MGS00_MOTION	*control ;
	MGS00_MOTION_CHANNEL		*channel ;
	MT_MAR_HEADER			*archive ;
	u_char				*cursor ;
	u_int				baseSize, channelSize, jointSize ;
	int				jointCount, size, i ;

	if( channelCount <= 0 || channelCount > MGS00_MOTION_MAX_LAYERS ) return NULL ;
	archive = MT_GetMotionArchives( motionResourceId ) ;
	if( archive == NULL ) return NULL ;
	jointCount = archive->joints ;
	if( jointCount <= 0 || jointCount > MGS00_MOTION_MAX_JOINTS ||
	    archive->n_motion <= 0 || archive->data_table == NULL ||
	    ( model != NULL && model->matrixCount < jointCount ) ) return NULL ;

	baseSize = sizeof( *control ) + jointCount * 4 * sizeof( FVECTOR ) ;
	channelSize = sizeof( *channel ) + sizeof( MGS00_MOTION_MOVE_SEGMENT ) +
		sizeof( MGS00_MOTION_MOVE2_SEGMENT ) + sizeof( MGS00_MOTION_ROOT_SEGMENT ) +
		sizeof( MGS00_MOTION_FIX_SEGMENT ) + 0x60 ;
	jointSize = sizeof( MGS00_MOTION_JOINT_SEGMENT ) ;
	if( flags & 2 ){
		baseSize += jointCount * 2 * sizeof( FVECTOR ) ;
		jointSize += sizeof( MGS00_MOTION_TRANS_SEGMENT ) ;
	}
	channelSize += jointCount * jointSize ;
	if( ( u_int )channelCount > ( INT_MAX - baseSize ) / channelSize ) return NULL ;
	size = ( int )( baseSize + channelCount * channelSize ) ;
	control = ( MGS00_MOTION * )MEM_Alloc( size, 2, 16 ) ;
	if( control == NULL ) return NULL ;
	memset( control, 0, size ) ;

	control->channels = ( MGS00_MOTION_CHANNEL * )( control + 1 ) ;
	cursor = ( u_char * )( control->channels + channelCount ) ;
	control->rotations = ( FVECTOR * )cursor ;
	cursor += jointCount * sizeof( FVECTOR ) ;
	control->adjustments = ( FVECTOR * )cursor ;
	cursor += jointCount * sizeof( FVECTOR ) ;
	control->absoluteRotations = ( FVECTOR * )cursor ;
	cursor += jointCount * sizeof( FVECTOR ) ;
	control->oldAbsoluteRotations = ( FVECTOR * )cursor ;
	cursor += jointCount * sizeof( FVECTOR ) ;
	if( flags & 2 ){
		control->translations = ( FVECTOR * )cursor ;
		cursor += jointCount * sizeof( FVECTOR ) ;
		control->oldTranslations = ( FVECTOR * )cursor ;
		cursor += jointCount * sizeof( FVECTOR ) ;
	}

	control->archive = archive ;
	control->channelCount = channelCount ;
	control->jointCount = jointCount ;
	control->flags = flags ;
	channel = control->channels ;
	for( i = 0 ; i < channelCount ; i++, channel++ ){
		if( i == 0 || ( flags & 1 ) ){
			channel->move = ( MGS00_MOTION_MOVE_SEGMENT * )cursor ;
			cursor += sizeof( *channel->move ) ;
			channel->move2 = ( MGS00_MOTION_MOVE2_SEGMENT * )cursor ;
			cursor += sizeof( *channel->move2 ) ;
			channel->root = ( MGS00_MOTION_ROOT_SEGMENT * )cursor ;
			cursor += sizeof( *channel->root ) ;
			channel->fix = ( MGS00_MOTION_FIX_SEGMENT * )cursor ;
			cursor += sizeof( *channel->fix ) ;
			channel->turn = cursor ;
			cursor += 0x60 ;
		}
		channel->motionResourceId = motionResourceId ;
		channel->archive = archive ;
		channel->joints = ( MGS00_MOTION_JOINT_SEGMENT * )cursor ;
		cursor += jointCount * sizeof( *channel->joints ) ;
		channel->rotations = control->rotations ;
		channel->motionNumber = -1 ;
		channel->playTick = 5.0F ;
		if( flags & 2 ){
			channel->translation = ( MGS00_MOTION_TRANS_SEGMENT * )cursor ;
			cursor += jointCount * sizeof( *channel->translation ) ;
		}
	}

	if( model != NULL ){
		control->sequence = motion_init_sequence( channelCount,
			motionResourceId, 0 ) ;
		control->sequenceTable = -1 ;
		if( control->sequence != NULL ){
			control->sequence->param = model ;
		}else{
			DBG_Printf( " no seq file[0x%x]\n", motionResourceId ) ;
		}
		control->mapName = -1 ;
	}
	control->interpolationWork = NULL ;
	return control ;
}

MGS00_MOTION *MGS00_MotionCreate( AN_MODEL *model, int channelCount,
	u_int motionResourceId, u_int flags )
{
	return motion_create_control( model, channelCount, motionResourceId,
		flags ) ;
}

static void motion_sequence_set_speed( MGS00_MOTION_SEQUENCE *sequence,
	float speed )
{
	MGS00_MOTION_SEQUENCE_INSTANCE *instance ;
	int i ;

	if( sequence == NULL ) return ;
	instance = sequence->instances;
	for( i = 0 ; i < sequence->instanceCount ; i++, instance++ ){
		instance->baseTick = speed ;
	}
}

static void motion_stop_sequence( MGS00_MOTION_SEQUENCE *sequence,
	int channel )
{
	if( sequence != NULL && channel >= 0 && channel < sequence->instanceCount ){
		sequence->instances[channel].flags = 0 ;
	}
}

static void motion_play_sequence( MGS00_MOTION_SEQUENCE *sequence,
	int channel, int motionNo, int flags,
	int loopTime )
{
	MGS00_MOTION_SEQUENCE_INSTANCE *instance ;
	MT_SAR_HEADER *archive ;
	MT_SAR_LIST *entry ;
	MGS00_MOTION_SEQUENCE_INSTANCE candidate;

	if( sequence == NULL ) return ;
	if( channel < 0 || channel >= sequence->instanceCount || motionNo < 0 ) return ;
	instance = &sequence->instances[channel] ;
	instance->flags = 0 ;
	archive = instance->archive ;
	if( archive == NULL || motionNo >= archive->n_datas ) return ;
	candidate = *instance;
	candidate.playNumber = motionNo;
	entry = MotionSequenceEntry( &candidate ) ;
	if( entry == NULL ) return ;
	if( entry->id == 0 ) return ;
	candidate.localHeader = entry->data;
	candidate.data = entry->data + entry->local_header_size;
	if( !MotionSequenceStreamValid( &candidate ) ) return ;
	instance->localHeader = candidate.localHeader;
	instance->data = candidate.data;
	instance->flags = flags ;
	instance->playNumber = motionNo ;
	instance->loopTime = ( float )loopTime ;
	instance->time = 0.0F ;
}

static void motion_reset_channel( MGS00_MOTION *motion,
	int channel )
{
	MGS00_MOTION_CHANNEL *state ;

	if( motion == NULL ) return ;
	state = &motion->channels[ channel ] ;
	state->motionNumber = -1 ;
	state->mask = 0 ;
	state->flags &= ~MGS00_MOTION_CHANNEL_PLAYING ;
	motion_stop_sequence( motion->sequence, channel ) ;
}

void MGS00_MotionSetSpeed( float speed,
	MGS00_MOTION *motion )
{
	MGS00_MOTION *control ;
	MGS00_MOTION_CHANNEL *channel ;
	int i ;

	if( motion == NULL ) return ;
	control = motion ;
	if( speed < 0.0F ) speed = 5.0F ;
	channel = control->channels ;
	for( i = 0 ; i < control->channelCount ; i++, channel++ ){
		channel->playTick = speed ;
	}
	motion_sequence_set_speed( control->sequence, speed ) ;
}

void MGS00_MotionSetChannelSpeed( float speed, MGS00_MOTION *motion,
	int channelIndex )
{
	MGS00_MOTION *control ;

	if( motion == NULL ) return ;
	if( speed < 0.0F ) speed = 5.0F ;
	control = motion ;
	control->channels[ channelIndex ].playTick = speed ;
	motion_sequence_set_speed( control->sequence, speed ) ;
}

static u_int motion_read_bits( u_short const *data, int bitPosition,
	u_int mask )
{
	u_int value ;

	value = ( u_int )data[ 0 ] | ( ( u_int )data[ 1 ] << 16 ) ;
	value >>= bitPosition ;
	if( bitPosition != 0 && ( mask >> ( 32 - bitPosition ) ) != 0 ){
		value |= ( u_int )data[ 2 ] << ( 32 - bitPosition ) ;
	}
	return value & mask ;
}

static int motion_read_signed_bits( u_short const *data,
	int bitPosition, int bitCount )
{
	u_int mask, value ;

	mask = ( ( u_int )1 << bitCount ) - 1 ;
	value = motion_read_bits( data, bitPosition, mask ) ;
	if( value & ( ( u_int )1 << ( bitCount - 1 ) ) ){
		value |= ~mask ;
	}
	return ( int )value ;
}

static void motion_advance_data( u_short **data, int *bitPosition,
	int bitCount )
{
	int position ;

	position = *bitPosition + bitCount ;
	*data += position >> 4 ;
	*bitPosition = position & 15 ;
}

static void motion_lerp_vector( FVECTOR *out, FVECTOR const *from,
	FVECTOR const *to, float t )
{
	float inverse ;

	inverse = 1.0F - t ;
	out->vx = from->vx * inverse + to->vx * t ;
	out->vy = from->vy * inverse + to->vy * t ;
	out->vz = from->vz * inverse + to->vz * t ;
	out->vw = 1.0F ;
}

static float motion_integer_ratio( int value,
	int bitCount )
{
	return ( float )value /
		( float )( ( ( u_int )1 << bitCount ) - 1 ) ;
}

static void motion_unpack_quaternion_parameters( int const *packed,
	int bitCount, float *angle, float *axis0, float *axis1,
	int *signs )
{
	*angle = motion_integer_ratio( packed[ 0 ], bitCount ) *
		3.1415927F ;
	*axis0 = motion_integer_ratio( packed[ 1 ], bitCount ) ;
	*axis1 = motion_integer_ratio( packed[ 2 ], bitCount ) ;
	*signs = packed[ 3 ] ;
}

static void motion_decode_quaternion( FVECTOR *out, int const *packed,
	int bitCount )
{
	float angle, axis0, axis1, axis2, length, sine ;
	int signs ;

	motion_unpack_quaternion_parameters( packed, bitCount,
		&angle, &axis0, &axis1, &signs ) ;
	axis2 = 1.0F - axis0 - axis1 ;
	if( signs & 1 ) axis0 = -axis0 ;
	if( signs & 2 ) axis1 = -axis1 ;
	if( signs & 4 ) axis2 = -axis2 ;
	length = MGS00_MathSqrtf(
		axis0 * axis0 + axis1 * axis1 + axis2 * axis2 ) ;
	axis0 /= length ;
	axis1 /= length ;
	axis2 /= length ;
	angle *= 0.5F ;
	sine = MGS00_MathSinf( angle ) ;
	out->vx = axis0 * sine ;
	out->vy = axis1 * sine ;
	out->vz = axis2 * sine ;
	out->vw = MGS00_MathCosf( angle ) ;
}

static void motion_read_quaternion( u_short const *data, int bitPosition,
	FVECTOR *out, int bitCount, u_int mask )
{
	int packed[ 4 ] ;
	int i, value ;

	for( i = 0 ; i < 3 ; i++ ){
		value = ( int )motion_read_bits( data, bitPosition, mask ) ;
		if( value & ( ( u_int )1 << ( bitCount - 1 ) ) ){
			value |= ~mask ;
		}
		if( value < 0 ) value += mask + 1 ;
		packed[ i ] = value ;
		bitPosition += bitCount ;
		data += bitPosition >> 4 ;
		bitPosition &= 15 ;
	}
	value = ( int )motion_read_bits( data, bitPosition, 7 ) ;
	if( value & 4 ) value |= -8 ;
	if( value < 0 ) value += 8 ;
	packed[ 3 ] = value ;
	motion_decode_quaternion( out, packed, bitCount ) ;
}

static int motion_shift_header_mask( u_int mask[ 4 ] )

{
	u_int bit ;

	bit = mask[ 0 ] & 1 ;
	mask[ 0 ] = ( mask[ 0 ] >> 1 ) | ( mask[ 1 ] << 31 ) ;
	mask[ 1 ] = ( mask[ 1 ] >> 1 ) | ( mask[ 2 ] << 31 ) ;
	mask[ 2 ] = ( mask[ 2 ] >> 1 ) | ( mask[ 3 ] << 31 ) ;
	mask[ 3 ] >>= 1 ;
	return ( int )bit ;
}

static void motion_set_next_quaternion( MGS00_MOTION_JOINT_SEGMENT *joint,
	int bitCount, u_int mask )
{
	u_short *data ;
	int bitPosition, length ;

	joint->previous = joint->next ;
	joint->previousControl = joint->nextControl ;
	data = joint->data ;
	bitPosition = joint->bitPosition ;
	length = ( int )motion_read_bits( data, bitPosition, 0xff ) ;
	motion_advance_data( &data, &bitPosition, 8 ) ;
	motion_read_quaternion( data, bitPosition, &joint->next,
		bitCount, mask ) ;
	motion_advance_data( &data, &bitPosition, bitCount * 3 + 3 ) ;
	joint->interpolationTime = ( float )length * joint->baseTick ;
	joint->inverseTime = 1.0F / joint->interpolationTime ;
	joint->data = data ;
	joint->bitPosition = bitPosition ;
}

static void motion_init_move( MGS00_MOTION_CHANNEL *channel,
	MT3_FILE_HEADER *file )
{
	MGS00_MOTION_MOVE_SEGMENT *move ;
	u_short *data ;
	u_short bits ;

	move = channel->move ;
	data = channel->data + file->move_offset ;
	move->data = data ;
	move->bitPosition = 0 ;
	move->averageHeight = ( float )( short )*data++ ;
	bits = *data++ ;
	move->xBits = ( u_char )( bits & 15 ) ;
	move->yBits = ( u_char )( ( bits >> 4 ) & 15 ) ;
	move->zBits = ( u_char )( ( bits >> 8 ) & 15 ) ;
	move->data = data ;
	move->bitPosition = 0 ;
	move->baseTick = ( float )file->motion_base_tick ;
	move->interpolationTime = move->baseTick ;
	move->time = move->interpolationTime ;
	move->totalTime = 0.0F ;
}

static void motion_init_move2( MGS00_MOTION_CHANNEL *channel,
	MT3_FILE_HEADER *file )
{
	MGS00_MOTION_MOVE2_SEGMENT *move ;
	u_short *data ;
	int bitPosition, length ;

	move = channel->move2 ;
	data = channel->data + file->move_offset ;
	move->data = data ;
	move->bitPosition = 0 ;
	move->oldPosition.vx = MGS00_MotionFloat16( data[ 0 ] ) ;
	move->oldPosition.vy = MGS00_MotionFloat16( data[ 1 ] ) ;
	move->oldPosition.vz = MGS00_MotionFloat16( data[ 2 ] ) ;
	data += 3 ;
	move->previous = move->oldPosition ;
	move->baseTick = ( float )file->motion_base_tick ;
	move->totalTime = 0.0F ;
	move->time = move->baseTick ;
	move->scale = 1.0F / move->baseTick ;
	bitPosition = 0 ;
	length = ( int )motion_read_bits( data, bitPosition, 0xff ) ;
	motion_advance_data( &data, &bitPosition, 8 ) ;
	move->interpolationTime = ( float )length * move->baseTick ;
	move->next.vx = MGS00_MotionFloat16(
		( u_short )motion_read_bits( data, bitPosition, 0xffff ) ) ;
	motion_advance_data( &data, &bitPosition, 16 ) ;
	move->next.vy = MGS00_MotionFloat16(
		( u_short )motion_read_bits( data, bitPosition, 0xffff ) ) ;
	motion_advance_data( &data, &bitPosition, 16 ) ;
	move->next.vz = MGS00_MotionFloat16(
		( u_short )motion_read_bits( data, bitPosition, 0xffff ) ) ;
	motion_advance_data( &data, &bitPosition, 16 ) ;
	move->inverseTime = 1.0F / move->interpolationTime ;
	move->data = data ;
	move->bitPosition = bitPosition ;
}

static void motion_init_root( MGS00_MOTION_CHANNEL *channel,
	MT3_FILE_HEADER *file )
{
	MGS00_MOTION_ROOT_SEGMENT *root ;
	MT_ROOT_TRACK track ;
	MT_ROOT_KEY const *key ;

	root = channel->root ;
	track = MT_GetRootTrack( file ) ;
	key = track.keys ;
	root->data = key + 1 ;
	root->bitPosition = 0 ;
	root->baseTick = ( float )file->motion_base_tick ;
	root->totalTime = 0.0F ;
	root->time = root->baseTick ;
	root->interpolationTime = ( float )key->duration * root->baseTick ;
	root->next.vx = ( float )key->deltaX ;
	root->next.vy = ( float )key->height ;
	root->next.vz = ( float )key->deltaZ ;
	root->oldPosition.vx = 0.0F ;
	root->oldPosition.vy = 0.0F ;
	root->oldPosition.vz = 0.0F ;
	root->inverseTime = 1.0F / root->interpolationTime ;
}

static void motion_init_fix( MGS00_MOTION_CHANNEL *channel,
	MT3_FILE_HEADER *file )
{
	MGS00_MOTION_FIX_SEGMENT *fix ;
	u_short *data ;

	fix = channel->fix ;
	data = channel->data + file->fix_offset ;
	fix->data = data + 2 ;
	fix->bitPosition = 0 ;
	fix->baseTick = ( float )file->motion_base_tick ;
	fix->interpolationTime = ( float )data[ 0 ] * fix->baseTick ;
	fix->time = fix->baseTick ;
	fix->totalTime = 0.0F ;
	fix->joint = ( short )data[ 1 ] ;
	fix->flags = 1 ;
}

static void motion_init_joints( MGS00_MOTION_CHANNEL *channel,
	MT3_FILE_HEADER *file )
{
	MGS00_MOTION_JOINT_SEGMENT *joint ;
	u_int headerMask[ 4 ] ;
	int stream, i ;

	memcpy( headerMask, file->joint_stream_mask, sizeof( headerMask ) ) ;
	joint = channel->joints ;
	for( i = 0 ; i < file->rot_units ; i++, joint++ ){
		stream = motion_shift_header_mask( headerMask ) ;
		joint->data = channel->data + file->joint_offsets[ i ] ;
		joint->bitPosition = 0 ;
		joint->baseTick = ( float )file->motion_base_tick ;
		motion_set_next_quaternion( joint,
			( ( signed char * )file->track_bits )[ stream ],
			channel->quaternionMask[ stream ] ) ;
		joint->totalTime = 0.0F ;
		joint->time = joint->baseTick ;
	}
}

static void motion_init_translations( MGS00_MOTION_CHANNEL *channel,
	MT3_FILE_HEADER *file )
{
	MGS00_MOTION_TRANS_SEGMENT *translation ;
	u_short *data ;
	int bitPosition, length, i ;

	translation = channel->translation ;
	if( ( file->flag & MT3_FLAG_TRANS_PART ) == 0 ){
		for( i = 0 ; i < file->rot_units ; i++, translation++ ){
			translation->data = NULL ;
		}
		return ;
	}
	for( i = 0 ; i < file->rot_units ; i++, translation++ ){
		data = channel->data +
			file->joint_offsets[ i + file->rot_units ] ;
		translation->data = data ;
		translation->bitPosition = 0 ;
		translation->baseTick = ( float )file->motion_base_tick ;
		translation->totalTime = 0.0F ;
		translation->time = translation->baseTick ;
		translation->scale = 1.0F / translation->baseTick ;
		bitPosition = 0 ;
		length = ( int )motion_read_bits( data, bitPosition, 0xff ) ;
		motion_advance_data( &data, &bitPosition, 8 ) ;
		translation->interpolationTime =
			( float )length * translation->baseTick ;
		translation->next.vx = MGS00_MotionFloat16(
			( u_short )motion_read_bits( data, bitPosition, 0xffff ) ) ;
		motion_advance_data( &data, &bitPosition, 16 ) ;
		translation->next.vy = MGS00_MotionFloat16(
			( u_short )motion_read_bits( data, bitPosition, 0xffff ) ) ;
		motion_advance_data( &data, &bitPosition, 16 ) ;
		translation->next.vz = MGS00_MotionFloat16(
			( u_short )motion_read_bits( data, bitPosition, 0xffff ) ) ;
		motion_advance_data( &data, &bitPosition, 16 ) ;
		translation->inverseTime =
			1.0F / translation->interpolationTime ;
		translation->data = data ;
		translation->bitPosition = bitPosition ;
	}
}

int MGS00_MotionSetChannelData( MGS00_MOTION_CHANNEL *channel,
	MT3_FILE_HEADER *file, int startTime )
{
	float tick, savedTick ;
	int flags ;

	if( channel == NULL || file == NULL || file->archives_data == NULL ||
	    ( uintptr_t )file->archives_data % 2 != 0 || file->archives_size < 0 ||
	    ( u_int )file->archives_size > ( UINTPTR_MAX - ( uintptr_t )file->archives_data ) / 2 ||
	    file->motion_base_tick <= 0 || file->motion_length <= 0 ||
	    file->motion_length > INT_MAX / file->motion_base_tick ||
	    file->rot_units < 0 || file->rot_units > MGS00_MOTION_MAX_JOINTS ||
	    ( channel->archive != NULL && file->rot_units > channel->archive->joints ) ||
	    file->track_bits[ 0 ] == 0 || file->track_bits[ 0 ] > 31 ||
	    file->track_bits[ 1 ] == 0 || file->track_bits[ 1 ] > 31 || startTime < 0 ) return 0 ;
	if( ( file->flag & MT3_FLAG_ROOT_PART ) != 0 && file->root_offset != file->fix_offset &&
	    !MT_HasRootTrack( file ) ) return 0 ;
	channel->file = file ;
	channel->data = ( u_short * )file->archives_data ;
	tick = ( float )file->motion_base_tick ;
	channel->motionTick = tick ;
	channel->totalTime = ( float )file->motion_length * tick ;
	channel->flags = 0 ;
	channel->time = ( int )( ( float )startTime / tick ) ;
	channel->loop = 0 ;
	channel->lastCheckTime = startTime ;
	channel->inverseTotalTime = 1.0F / channel->totalTime ;
	channel->playTime = tick + ( float )startTime ;
	channel->quaternionMask[ 0 ] =
		( 1U << file->track_bits[ 0 ] ) - 1U ;
	channel->quaternionMask[ 1 ] =
		( 1U << file->track_bits[ 1 ] ) - 1U ;
	flags = file->flag ;
	if( channel->move != NULL && ( flags & 1 ) ){
		motion_init_move( channel, file ) ;
	}
	if( channel->move2 != NULL && ( flags & 0x20 ) ){
		motion_init_move2( channel, file ) ;
	}
	if( channel->root != NULL && MT_HasRootTrack( file ) ){
		motion_init_root( channel, file ) ;
	}
	if( channel->fix != NULL ){
		if( flags & 4 ){
			motion_init_fix( channel, file ) ;
		}else{
			channel->fix->joint = -1 ;
		}
	}
	if( channel->joints != NULL && ( flags & 2 ) ){
		motion_init_joints( channel, file ) ;
	}
	if( channel->translation != NULL ){
		motion_init_translations( channel, file ) ;
	}

	if( startTime == 0 ) return 1 ;
	savedTick = channel->playTick ;
	channel->playTick = ( float )startTime ;
	if( channel->move != NULL && ( flags & 1 ) ){
		MGS00_MotionPlayMove( channel, 0 ) ;
	}
	if( channel->move2 != NULL && ( flags & 0x20 ) ){
		if( channel->playTick > savedTick ){
			channel->playTick -= savedTick ;
			MGS00_MotionPlayMove2( channel, 0 ) ;
			channel->playTick = savedTick ;
			MGS00_MotionPlayMove2( channel, 0 ) ;
			channel->playTick = ( float )startTime ;
		}else{
			MGS00_MotionPlayMove2( channel, 0 ) ;
		}
	}
	if( channel->root != NULL && MT_HasRootTrack( file ) ){
		if( channel->playTick > savedTick ){
			channel->playTick -= savedTick ;
			MGS00_MotionPlayRoot( channel, 0 ) ;
			channel->playTick = savedTick ;
			MGS00_MotionPlayRoot( channel, 0 ) ;
			channel->playTick = ( float )startTime ;
		}else{
			MGS00_MotionPlayRoot( channel, 0 ) ;
		}
	}
	if( channel->fix != NULL && ( flags & 4 ) ){
		MGS00_MotionPlayFix( channel, 0 ) ;
	}
	if( channel->joints != NULL && ( flags & 2 ) ){
		MGS00_MotionPlayJoints( channel, 0 ) ;
	}
	if( channel->translation != NULL ){
		MGS00_MotionPlayTranslations( channel, 0 ) ;
	}
	channel->playTick = savedTick ;
	return 1 ;
}

void MGS00_MotionPlayMove( MGS00_MOTION_CHANNEL *channel,
	int end )
{
	MGS00_MOTION_MOVE_SEGMENT *move ;
	u_short *data ;
	float totalTime, previousTime ;
	int bitPosition ;

	( void )end ;
	move = channel->move ;
	data = move->data ;
	bitPosition = move->bitPosition ;
	totalTime = ( float )channel->file->motion_length *
		( float )channel->file->motion_base_tick ;
	move->step.vx = 0.0F ;
	move->step.vz = 0.0F ;
	move->time += channel->playTick ;
	while( move->time > move->interpolationTime ){
		move->step.vx += ( float )motion_read_signed_bits( data,
			bitPosition, move->xBits ) ;
		motion_advance_data( &data, &bitPosition, move->xBits ) ;
		move->step.vy = ( float )motion_read_signed_bits( data,
			bitPosition, move->yBits ) ;
		move->step.vw = move->step.vy + move->averageHeight ;
		motion_advance_data( &data, &bitPosition, move->yBits ) ;
		move->step.vz += ( float )motion_read_signed_bits( data,
			bitPosition, move->zBits ) ;
		motion_advance_data( &data, &bitPosition, move->zBits ) ;
		previousTime = move->interpolationTime ;
		move->totalTime += previousTime ;
		move->time -= previousTime ;
		if( move->totalTime > totalTime ){
			move->totalTime -= totalTime ;
			data = channel->data + channel->file->move_offset + 2 ;
			bitPosition = 0 ;
		}
	}
	move->data = data ;
	move->bitPosition = bitPosition ;
}

void MGS00_MotionPlayMove2( MGS00_MOTION_CHANNEL *channel,
	int end )
{
	MGS00_MOTION_MOVE2_SEGMENT *move ;
	u_short *data ;
	FVECTOR position ;
	float totalTime ;
	int bitPosition, length ;

	( void )end ;
	move = channel->move2 ;
	data = move->data ;
	bitPosition = move->bitPosition ;
	totalTime = ( float )channel->file->motion_length *
		( float )channel->file->motion_base_tick ;
	motion_lerp_vector( &position, &move->previous, &move->next,
		move->time * move->inverseTime ) ;
	move->step.vx = position.vx - move->oldPosition.vx ;
	move->step.vy = position.vy - move->oldPosition.vy ;
	move->step.vz = position.vz - move->oldPosition.vz ;
	move->step.vw = position.vy ;
	move->oldPosition = position ;
	channel->move->step = move->step ;
	move->time += channel->playTick ;
	while( move->time > move->interpolationTime ){
		move->totalTime += move->interpolationTime ;
		move->time -= move->interpolationTime ;
		if( move->totalTime < totalTime ){
			move->previousDerivative = move->nextDerivative ;
			move->previous = move->next ;
		}else{
			move->totalTime -= totalTime ;
			data = channel->data + channel->file->move_offset ;
			bitPosition = 0 ;
			move->previousDerivative = move->nextDerivative ;
			move->previous.vx = MGS00_MotionFloat16( data[ 0 ] ) ;
			move->previous.vy = MGS00_MotionFloat16( data[ 1 ] ) ;
			move->previous.vz = MGS00_MotionFloat16( data[ 2 ] ) ;
			data += 3 ;
			move->oldPosition.vx -=
				move->next.vx - move->previous.vx ;
			move->oldPosition.vy -=
				move->next.vy - move->previous.vy ;
			move->oldPosition.vz -=
				move->next.vz - move->previous.vz ;
		}
		length = ( int )motion_read_bits( data, bitPosition, 0xff ) ;
		motion_advance_data( &data, &bitPosition, 8 ) ;
		move->interpolationTime = ( float )length * move->baseTick ;
		move->next.vx = MGS00_MotionFloat16(
			( u_short )motion_read_bits( data, bitPosition, 0xffff ) ) ;
		motion_advance_data( &data, &bitPosition, 16 ) ;
		move->next.vy = MGS00_MotionFloat16(
			( u_short )motion_read_bits( data, bitPosition, 0xffff ) ) ;
		motion_advance_data( &data, &bitPosition, 16 ) ;
		move->next.vz = MGS00_MotionFloat16(
			( u_short )motion_read_bits( data, bitPosition, 0xffff ) ) ;
		motion_advance_data( &data, &bitPosition, 16 ) ;
		move->inverseTime = 1.0F / move->interpolationTime ;
	}
	move->data = data ;
	move->bitPosition = bitPosition ;
}

void MGS00_MotionPlayRoot( MGS00_MOTION_CHANNEL *channel,
	int end )
{
	MGS00_MOTION_ROOT_SEGMENT *root ;
	MT_ROOT_TRACK track ;
	MT_ROOT_KEY const *key, *limit ;
	FVECTOR position ;
	float totalTime, t ;

	( void )end ;
	if( channel == NULL || channel->root == NULL || channel->file == NULL ) return ;
	root = channel->root ;
	track = MT_GetRootTrack( channel->file ) ;
	if( track.count == 0 ){
		if( ( channel->file->flag & MT3_FLAG_MOVE2_PART ) != 0 && channel->move2 != NULL ){
			root->step = channel->move2->step ;
		}else if( channel->move != NULL ){
			root->step = channel->move->step ;
		}else{
			memset( &root->step, 0, sizeof( root->step ) ) ;
		}
		return ;
	}
	key = root->data ;
	limit = track.keys + track.count ;
	totalTime = ( float )channel->file->motion_length *
		( float )channel->file->motion_base_tick ;
	t = root->time * root->inverseTime ;
	position.vx = ( root->next.vx - root->previous.vx ) * t +
		root->previous.vx ;
	position.vy = ( root->next.vy - root->previous.vy ) * t +
		root->previous.vy ;
	position.vz = ( root->next.vz - root->previous.vz ) * t +
		root->previous.vz ;
	root->step.vx = position.vx - root->oldPosition.vx ;
	root->step.vy = position.vy - root->oldPosition.vy ;
	root->step.vz = position.vz - root->oldPosition.vz ;
	root->step.vw = position.vy ;
	position.vw = root->oldPosition.vw ;
	root->oldPosition = position ;
	root->time += channel->playTick ;
	while( root->time > root->interpolationTime ){
		root->totalTime += root->interpolationTime ;
		root->time -= root->interpolationTime ;
		if( root->totalTime < totalTime ){
			root->previous = root->next ;
			if( key == limit ){
				root->interpolationTime = totalTime - root->totalTime ;
			}else{
				root->interpolationTime = ( float )key->duration * root->baseTick ;
				root->next.vx += key->deltaX ;
				root->next.vy = key->height ;
				root->next.vz += key->deltaZ ;
				key++ ;
			}
		}else{
			root->totalTime -= totalTime ;
			key = track.keys ;
			root->oldPosition.vx -= root->next.vx ;
			root->oldPosition.vz -= root->next.vz ;
			root->previous.vx = 0.0F ;
			root->previous.vy = root->next.vy ;
			root->previous.vz = 0.0F ;
			root->interpolationTime =
				( float )key->duration * root->baseTick ;
			root->next.vx = key->deltaX ;
			root->next.vy = key->height ;
			root->next.vz = key->deltaZ ;
			key++ ;
		}
		root->inverseTime = 1.0F / root->interpolationTime ;
	}
	root->data = key ;
}

void MGS00_MotionPlayFix( MGS00_MOTION_CHANNEL *channel,
	int end )
{
	MGS00_MOTION_FIX_SEGMENT *fix ;
	u_short *data ;
	float totalTime ;

	( void )end ;
	fix = channel->fix ;
	data = fix->data ;
	totalTime = ( float )channel->file->motion_length *
		( float )channel->file->motion_base_tick ;
	fix->time += channel->playTick ;
	while( fix->time > fix->interpolationTime ){
		fix->totalTime += fix->interpolationTime ;
		fix->time -= fix->interpolationTime ;
		if( fix->totalTime >= totalTime ){
			fix->totalTime -= totalTime ;
			data = channel->data + channel->file->fix_offset ;
		}
		fix->interpolationTime = ( float )data[ 0 ] * fix->baseTick ;
		fix->joint = ( short )data[ 1 ] ;
		fix->flags = 1 ;
		data += 2 ;
	}
	fix->data = data ;
}

void MGS00_MotionPlayTranslations( MGS00_MOTION_CHANNEL *channel,
	int end )
{
	MGS00_MOTION_TRANS_SEGMENT *translation ;
	u_short *data ;
	FVECTOR position ;
	float totalTime ;
	int bitPosition, length, i ;

	( void )end ;
	translation = channel->translation ;
	if( translation->data == NULL ){
		for( i = 0 ; i < channel->file->rot_units ;
		     i++, translation++ ){
			translation->position.vx = 0.0F ;
			translation->position.vy = 0.0F ;
			translation->position.vz = 0.0F ;
		}
		return ;
	}
	totalTime = ( float )channel->file->motion_length *
		( float )channel->file->motion_base_tick ;
	for( i = 0 ; i < channel->file->rot_units ;
	     i++, translation++ ){
		data = translation->data ;
		bitPosition = translation->bitPosition ;
		motion_lerp_vector( &position, &translation->previous,
			&translation->next,
			translation->time * translation->inverseTime ) ;
		translation->position = position ;
		translation->time += channel->playTick ;
		while( translation->time > translation->interpolationTime ){
			translation->totalTime += translation->interpolationTime ;
			translation->time -= translation->interpolationTime ;
			translation->previousDerivative =
				translation->nextDerivative ;
			translation->previous = translation->next ;
			if( translation->totalTime >= totalTime ){
				translation->totalTime -= totalTime ;
				data = channel->data + channel->file->joint_offsets[
					i + channel->file->rot_units ] ;
				bitPosition = 0 ;
			}
			length = ( int )motion_read_bits( data,
				bitPosition, 0xff ) ;
			motion_advance_data( &data, &bitPosition, 8 ) ;
			translation->interpolationTime =
				( float )length * translation->baseTick ;
			translation->next.vx = MGS00_MotionFloat16(
				( u_short )motion_read_bits( data,
					bitPosition, 0xffff ) ) ;
			motion_advance_data( &data, &bitPosition, 16 ) ;
			translation->next.vy = MGS00_MotionFloat16(
				( u_short )motion_read_bits( data,
					bitPosition, 0xffff ) ) ;
			motion_advance_data( &data, &bitPosition, 16 ) ;
			translation->next.vz = MGS00_MotionFloat16(
				( u_short )motion_read_bits( data,
					bitPosition, 0xffff ) ) ;
			motion_advance_data( &data, &bitPosition, 16 ) ;
			translation->inverseTime =
				1.0F / translation->interpolationTime ;
		}
		translation->data = data ;
		translation->bitPosition = bitPosition ;
	}
}

void MGS00_MotionPlayJoints( MGS00_MOTION_CHANNEL *channel,
	int end )
{
	MGS00_MOTION_JOINT_SEGMENT *joint ;
	u_int headerMask[ 4 ] ;
	float totalTime ;
	int stream, bitCount, i ;

	( void )end ;
	memcpy( headerMask, channel->file->joint_stream_mask,
		sizeof( headerMask ) ) ;
	totalTime = ( float )channel->file->motion_length *
		( float )channel->file->motion_base_tick ;
	joint = channel->joints ;
	for( i = 0 ; i < channel->file->rot_units ; i++, joint++ ){
		stream = motion_shift_header_mask( headerMask ) ;
		bitCount = ( ( signed char * )channel->file->track_bits )[
			stream ] ;
		joint->time += channel->playTick ;
		while( joint->time > joint->interpolationTime ){
			joint->totalTime += joint->interpolationTime ;
			joint->time -= joint->interpolationTime ;
			if( joint->totalTime >= totalTime ){
				joint->totalTime -= totalTime ;
				joint->data = channel->data +
					channel->file->joint_offsets[ i ] ;
				joint->bitPosition = 0 ;
			}
			motion_set_next_quaternion( joint, bitCount,
				channel->quaternionMask[ stream ] ) ;
		}
	}
}

void MGS00_MotionQuatSlerp( FVECTOR *result, FVECTOR *previous,
	FVECTOR *next, float time )
{
	MT_QuatSlerp( time, result, previous, next ) ;
}

static u_long64 motion_interpolation_joint_mask( int joint )
{
	u_int mask ;

	mask = 1U << ( joint & 31 ) ;
	if( mask & 0x80000000U ) return 0xffffffff00000000ULL | mask ;
	return mask ;
}

static void motion_advance_interpolation(
	MGS00_MOTION *control )
{
	MGS00_MOTION_INTERPOLATION_JOINT *joint ;
	FVECTOR *rotation, *oldRotation, *translation, *oldTranslation ;
	u_long64 selected ;
	float time ;
	int i ;

	if( control->interpolationCount != 0 ){
		control->interpolationCount -= 5 ;
		control->interpolationTime += control->interpolationStep ;
		if( control->interpolationCount <= 0 ){
			control->interpolationCount = 0 ;
			if( control->flags & 0x400 ){
				control->interpolationMask &= 0x7fffffffULL ;
			}else{
				control->interpolationMask = 0 ;
			}
		}
	}

	if( control->flags & 0x400 ){
		joint = control->interpolationWork ;
		for( i = control->jointCount - 1 ; i >= 0 ; i-- ){
			if( joint[ i ].remaining != 0 ){
				joint[ i ].time += joint[ i ].step ;
				joint[ i ].remaining -= 5 ;
				if( joint[ i ].remaining <= 0 ){
					joint[ i ].remaining = 0 ;
					joint[ i ].time = 0.0F ;
					control->interpolationMask &=
						~motion_interpolation_joint_mask( i ) ;
				}
			}
		}
	}

	selected = control->interpolationMask ;
	rotation = MGS00_MotionWorkspace.phase.pose.rotations ;
	oldRotation = control->oldAbsoluteRotations ;
	joint = control->interpolationWork ;
	for( i = 0 ; i < control->jointCount ; i++ ){
		if( selected & 1 ){
			MT_QuatNormalize( rotation, rotation ) ;
			time = ( control->flags & 0x400 ) ?
				joint[ i ].time : control->interpolationTime ;
			MGS00_MotionQuatSlerp( rotation, oldRotation, rotation, time ) ;
		}
		selected >>= 1 ;
		rotation++ ;
		oldRotation++ ;
	}

	if( control->flags & 2 ){
		selected = control->interpolationMask ;
		translation = MGS00_MotionWorkspace.phase.pose.translations ;
		oldTranslation = control->oldTranslations ;
		for( i = 0 ; i < control->jointCount ; i++ ){
			if( selected & 1 ){
				time = ( control->flags & 0x400 ) ?
					joint[ i ].time :
					control->interpolationTime ;
				AN_VecLerp( time, translation, translation,
					oldTranslation ) ;
			}
			selected >>= 1 ;
			translation++ ;
			oldTranslation++ ;
		}
	}
}

static void motion_advance_fixed_joint( MGS00_MOTION *control,
	AN_MODEL *model )
{
	MGS00_MOTION_FIX_SEGMENT *fix ;
	AN_SKELETON *skeleton ;
	FVECTOR *rotation ;
	FMATRIX root, matrix ;
	FVECTOR vector, total ;
	int child, parent ;

	fix = control->channels[ 0 ].fix ;
	if( fix == NULL || fix->joint == -1 ) return ;

	if( model->localSource != NULL ){
		root = *model->localSource ;
	}else{
		root = model->local ;
	}
	skeleton = model->skeleton ;
	rotation = MGS00_MotionWorkspace.phase.pose.rotations ;
	total.vx = 0.0F ;
	total.vy = 0.0F ;
	total.vz = 0.0F ;
	total.vw = 1.0F ;
	child = fix->joint ;
	DBG_Printf( "[motion] fixed model=%p skeleton=%p child=%d count=%d fix=%p\n",
		model, skeleton, child, model->matrixCount, fix ) ;
	while( child != 0 ){
		parent = skeleton[ child ].parentIndex ;
		MT_QuatToMatrix( &matrix, &rotation[ parent ] ) ;
		vector = skeleton[ child ].trans ;
		vector.vw = 0.0F ;
		MGS00_ApplyMatrix( &vector, &matrix, &vector ) ;
		total.vx += vector.vx ;
		total.vy += vector.vy ;
		total.vz += vector.vz ;
		child = parent ;
	}
	MGS00_ApplyMatrix( &total, &root, &total ) ;
	total.vx += control->step.vx ;
	total.vz += control->step.vz ;
	if( fix->flags != 0 ){
		fix->position = total ;
		fix->flags = 0 ;
	}
	control->step.vx = fix->position.vx - total.vx ;
	control->step.vz = fix->position.vz - total.vz ;
}

static void motion_advance( MGS00_MOTION *control,
	AN_MODEL *model )
{
	FVECTOR *rotation, *translation ;
	int i ;

	rotation = MGS00_MotionWorkspace.phase.pose.rotations ;
	memcpy( rotation, control->absoluteRotations,
		control->jointCount * sizeof( FVECTOR ) ) ;
	if( control->flags & 2 ){
		translation = MGS00_MotionWorkspace.phase.pose.translations ;
		memcpy( translation, control->translations,
			control->jointCount * sizeof( FVECTOR ) ) ;
	}

	motion_advance_interpolation( control ) ;
	rotation = MGS00_MotionWorkspace.phase.pose.rotations ;
	for( i = 0 ; i < control->jointCount ; i++, rotation++ ){
		MT_QuatNormalize( rotation, rotation ) ;
	}
	memcpy( control->absoluteRotations, MGS00_MotionWorkspace.phase.pose.rotations,
		control->jointCount * sizeof( FVECTOR ) ) ;
	if( control->flags & 2 ){
		memcpy( control->translations, MGS00_MotionWorkspace.phase.pose.translations,
			control->jointCount * sizeof( FVECTOR ) ) ;
	}
	motion_advance_fixed_joint( control, model ) ;
}

void MGS00_MotionAdvance( MGS00_MOTION *motion,
	AN_MODEL *model )
{
	motion_advance( motion, model ) ;
}

void MGS00_MotionSetAction( MGS00_MOTION *motion, int channelIndex,
	int motionNo, int startTime, u_long mask )
{
	MGS00_MOTION *control ;
	MGS00_MOTION_CHANNEL *channel ;
	MT3_FILE_HEADER *file, *previous ;
	FMATRIX matrix ;
	FVECTOR x, y, angleVector, correction ;
	float angle, halfCosine ;
	int i ;

	if( motion == NULL || channelIndex < 0 || channelIndex >= motion->channelCount ||
	    motion->channels == NULL || motionNo < 0 || startTime < 0 ) return ;
	control = motion ;
	channel = &control->channels[ channelIndex ] ;
	if( control->archive == NULL ){
		file = FS_GetResource(
			( u_int )motionNo | 0x0b000000U ).data ;
	}else{
		if( control->archive->n_motion <= 0 || control->archive->data_table == NULL ) return ;
		if( motionNo >= control->archive->n_motion ) motionNo = 0 ;
		file = control->archive->data_table[ motionNo ].addr ;
	}
	if( file == NULL || file->rot_units > control->jointCount ) return ;
	previous = channel->file ;
	if( !MGS00_MotionSetChannelData( channel, file, startTime ) ) return ;

	if( channelIndex == 0 && previous != NULL &&
	    ( previous->flag & MT3_FLAG_TURN_PART ) != 0 ){
		control->rotationCorrection = 0 ;
		MT_QuatToMatrix( &matrix, control->absoluteRotations ) ;
		if( fabsf( matrix.m[ 0 ][ 1 ] ) >
		    fabsf( matrix.m[ 2 ][ 1 ] ) ){
			y.vx = matrix.m[ 2 ][ 0 ] ;
			x.vx = matrix.m[ 2 ][ 2 ] ;
		}else{
			x.vx = matrix.m[ 0 ][ 0 ] ;
			y.vx = -matrix.m[ 0 ][ 2 ] ;
		}
		MT_QuatToMatrix( &matrix,
			&channel->joints->next ) ;
		if( fabsf( matrix.m[ 0 ][ 1 ] ) >
		    fabsf( matrix.m[ 2 ][ 1 ] ) ){
			y.vy = matrix.m[ 2 ][ 0 ] ;
			x.vy = matrix.m[ 2 ][ 2 ] ;
		}else{
			x.vy = matrix.m[ 0 ][ 0 ] ;
			y.vy = -matrix.m[ 0 ][ 2 ] ;
		}
		MT_Atan2_4( &angleVector, &y, &x ) ;
		angle = angleVector.vx - angleVector.vy ;
		halfCosine = GS_Cosf( angle * 0.5F ) ;
		correction.vx = 0.0F ;
		correction.vy = angle > 0.0F ?
			-sqrtf( 1.0F - halfCosine * halfCosine ) :
			sqrtf( 1.0F - halfCosine * halfCosine ) ;
		correction.vz = 0.0F ;
		correction.vw = halfCosine ;
		for( i = 0 ; i < control->jointCount ; i++ ){
			MT_QuatFromVectors( &control->absoluteRotations[ i ],
				&correction, &control->absoluteRotations[ i ] ) ;
		}
		control->rotationCorrection = ( int )(
			angle * 32768.0F / 3.1415927F ) ;
	}

	if( channelIndex == 0 ) mask = ( u_long )-1 ;
	channel->flags |= MGS00_MOTION_CHANNEL_PLAYING ;
	channel->motionNumber = motionNo ;
	channel->mask = mask ;
	if( mask & 1 ){
		control->oldRootHeight = control->rootHeight ;
	}
	switch( file->flag & MT3_FLAG_TYPE_MASK ){
	case 0:
		channel->mergeMask = 0 ;
		break ;
	case MT3_FLAG_TYPE_01:
		channel->mergeMask = 2 ;
		break ;
	}
	control->flags |= 0x800 ;
	motion_play_sequence( control->sequence, channelIndex, motionNo, 5,
		file->motion_base_tick * file->motion_length ) ;
}

void MGS00_MotionSetInterpolation( MGS00_MOTION *motion,
	int duration, u_long mask, int channelIndex )
{
	MGS00_MOTION *control ;
	MGS00_MOTION_INTERPOLATION_JOINT *joint ;
	FVECTOR *source, *target ;
	u_long selected ;
	float durationValue ;
	int i ;

	if( motion == NULL ) return ;
	control = motion ;
	if( channelIndex >= control->channelCount ||
	    ( ( control->flags & 0x400 ) != 0 && control->interpolationWork == NULL ) ) return ;
	if( channelIndex >= 0 && ( mask & 1 ) != 0 ){
		if( ( control->channels[ channelIndex ].flags & 0x1000 ) == 0 ){
			mask |= ( u_long )0xffff800000000000ULL ;
		}else{
			control->flags |= 0x1000 ;
		}
	}

	durationValue = ( float )duration ;
	selected = mask ;
	source = control->absoluteRotations ;
	target = control->oldAbsoluteRotations ;
	joint = control->interpolationWork ;
	for( i = 0 ; i < control->jointCount ; i++ ){
		if( ( control->flags & 0x400 ) != 0 &&
		    ( selected & 1 ) != 0 &&
		    ( float )joint->remaining - joint->time < durationValue ){
			source++ ;
			target++ ;
		}else{
			*target++ = *source++ ;
		}
		selected >>= 1 ;
		if( joint != NULL ) joint++ ;
	}
	if( control->flags & 2 ){
		source = control->translations ;
		target = control->oldTranslations ;
		for( i = 0 ; i < control->jointCount ; i++ ){
			*target++ = *source++ ;
		}
	}

	if( control->flags & 0x400 ){
		selected = mask ;
		joint = control->interpolationWork ;
		for( i = 0 ; i < control->jointCount ; i++, joint++ ){
			if( ( selected & 1 ) != 0 &&
			    ( float )joint->remaining - joint->time <
			    durationValue ){
				joint->remaining = ( short )duration ;
				joint->time = 0.0F ;
				joint->step = 5.0F / durationValue ;
				control->interpolationMask |=
					( ( u_long )1 << i ) ;
			}
			selected >>= 1 ;
		}
	}
	control->interpolationStep = 5.0F / durationValue ;
	control->interpolationCount = duration ;
	control->interpolationMask |= mask ;
	control->interpolationTime = 0.0F ;
}

void MGS00_CharacterConfigureMotion( MGS00_CHARACTER *character,
	int motionNo, int force, int interpolation, int channel,
	int startTime, int mask )
{
	u_int flags ;

	if( force == 0 ){
		if( channel == 0 ){
			if( motionNo == character->motionNo[ 0 ] ) return ;
		}else if( channel == 1 ){
			if( motionNo == character->motionNo[ 1 ] ) return ;
		}
	}
	if( channel == 0 ){
		character->motionNo[ 0 ] = ( short )motionNo ;
		motion_reset_channel(
			character->motion, 1 ) ;
	}else{
		character->motionNo[ 1 ] = ( short )motionNo ;
	}

	MGS00_MotionSetSpeed( -1.0F, character->motion ) ;
	MGS00_MotionSetAction( character->motion, channel, motionNo,
		startTime, ( u_long )( u_int )mask ) ;
	if( interpolation != 0 ){
		MGS00_MotionSetInterpolation( character->motion,
			interpolation, ( u_long )( u_int )mask, 0 ) ;
		MGS00_MotionAdvance( character->motion, character->model ) ;
	}
	character->motionTransitionTime = 0 ;
	flags = character->flags & ~( u_int )MGS00_CHAR_MOTION_TRANSITION ;
	character->flags = flags ;
}

void MGS00_MotionDestroy( MGS00_MOTION *motion )
{
	if( motion == NULL ) return ;
	if( motion->sequence != NULL ){
		MEM_Free( motion->sequence ) ;
	}
	if( motion->interpolationWork != NULL ){
		MEM_Free( motion->interpolationWork ) ;
	}
	MEM_Free( motion ) ;
}
