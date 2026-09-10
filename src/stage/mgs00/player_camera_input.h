#ifndef __MGS00_PLAYER_CAMERA_INPUT_H__
#define __MGS00_PLAYER_CAMERA_INPUT_H__

#include "player.h"

#define MGS00_PLAYER_CHAIN_ACTION_ACTIVE	0x00000100U
#define MGS00_PLAYER_CHAIN_ACTION_SECONDARY	0x00000200U

static void player_chain_update_input( MGS00_PLAYER_CHAIN *chain )
{
	MGS00_CHARACTER *owner ;
	float acceleration ;
	u_int flags ;

	owner = &chain->owner->character ;
	flags = chain->flags ;
	chain->flags &= ~0xc00U ;
	if( ( flags & 0x01020012U ) != 0 ){
		chain->values[ 3 ] *= 0.7F ;
		chain->values[ 4 ] = 0.0F ;
		chain->values[ 5 ] = 0.0F ;
	}else if( ( flags & 0x20U ) != 0 ){
		chain->values[ 3 ] *= 0.85F ;
		chain->values[ 4 ] = 0.0F ;
		chain->values[ 5 ] = 0.0F ;
	}else{
		if( ( flags & MGS00_PLAYER_CHAIN_ACTION_ACTIVE ) != 0 ){
			if( ( owner->actualVelocity.vx != 0.0F ||
			      owner->actualVelocity.vz != 0.0F ) &&
			    ( flags & 0x3000U ) != 0 ){
				chain->values[ 3 ] *= 0.99F ;
			}
			chain->values[ 4 ] = 0.0F ;
		}else{
			chain->values[ 4 ] *= 0.97F ;
			if( owner->cameraInput.vz != 0.0F ){
				acceleration = owner->cameraInput.vz * 0.1F *
					0.007874016F ;
				chain->values[ 4 ] += acceleration ;
				if( ( chain->values[ 4 ] > 0.0F &&
				      owner->cameraInput.vz < 0.0F ) ||
				    ( chain->values[ 4 ] < 0.0F &&
				      owner->cameraInput.vz > 0.0F ) ){
					chain->values[ 4 ] = 0.0F ;
				}
				chain->flags |= 0x400U ;
			}else{
				if( ( owner->actualVelocity.vx != 0.0F ||
				      owner->actualVelocity.vz != 0.0F ) &&
				    ( flags & 0x3000U ) != 0 ){
					chain->values[ 3 ] *= 0.99F ;
				}
				chain->values[ 4 ] *= 0.75F ;
			}
			if( chain->values[ 4 ] != 0.0F ){
				chain->values[ 3 ] += chain->values[ 4 ] ;
				if( chain->values[ 3 ] > 60.0F ){
					chain->values[ 3 ] = 60.0F ;
					chain->values[ 4 ] = 0.0F ;
				}else if( chain->values[ 3 ] < -40.0F ){
					chain->values[ 3 ] = -40.0F ;
					chain->values[ 4 ] = 0.0F ;
				}
			}
		}

		if( ( flags & MGS00_PLAYER_CHAIN_ACTION_SECONDARY ) != 0 ){
			chain->values[ 5 ] = 0.0F ;
		}else{
			chain->values[ 5 ] *= 0.96F ;
			if( owner->cameraInput.vx != 0.0F ){
				acceleration = owner->cameraInput.vx * 0.1F *
					0.007874016F ;
				chain->values[ 5 ] += acceleration ;
				if( ( chain->values[ 5 ] > 0.0F &&
				      owner->cameraInput.vx < 0.0F ) ||
				    ( chain->values[ 5 ] < 0.0F &&
				      owner->cameraInput.vx > 0.0F ) ){
					chain->values[ 5 ] = 0.0F ;
				}
				chain->flags |= 0x800U ;
				chain->weights[ 4 ] = 1.0F ;
			}else{
				chain->values[ 5 ] *= 0.75F ;
			}
			if( ( chain->values[ 5 ] > 0.0F &&
			      ( flags & 0x00400000U ) != 0 ) ||
			    ( chain->values[ 5 ] < 0.0F &&
			      ( flags & 0x00800000U ) != 0 ) ){
				chain->values[ 5 ] = 0.0F ;
			}
		}
	}
}

static float player_chain_limit_pitch( MGS00_PLAYER_CHAIN *chain )
{
	float angle, slope ;

	angle = chain->values[ 3 ] ;
	slope = chain->values[ 2 ] * 57.295776F ;
	if( angle > 0.0F ){
		if( angle + slope + 15.0F > 60.0F )
			angle = 60.0F - slope - 15.0F ;
	}else if( angle + slope - 15.0F < -40.0F ){
		angle = -40.0F - slope + 15.0F ;
	}
	chain->values[ 3 ] = angle ;
	return angle ;
}

static float player_chain_recovery_rate( float rate, u_int flags )
{
	if( ( flags & 0x02000018U ) == 0 ){
		rate = rate * 0.98F + 0.02F ;
	}else{
		rate = 1.0F ;
	}
	if( ( flags & 0xc00U ) != 0 ) rate = rate * 0.8F + 0.2F ;
	return rate ;
}

#endif
