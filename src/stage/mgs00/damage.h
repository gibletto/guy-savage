#ifndef __MGS00_DAMAGE_H__
#define __MGS00_DAMAGE_H__

#include "../../include/mgs_type.h"

typedef struct _MGS00_DAMAGE_STATE {
	u_int	id ;
	int	current ;
	int	maximum ;
	signed char	classId ;
	signed char	category ;
	signed char	variant ;
	float	attackDamage ;
	float	defense ;
	u_int	flags ;
	u_int	newlySetFlags ;
	u_int	previousFlags ;
	u_int	eventFlags ;
	u_int	hitSuppressionTime ;
} MGS00_DAMAGE_STATE ;

/* MGS00_DAMAGE_STATE.flags: set alongside hitSuppressionTime and cleared the
   moment it runs out, so nothing can land a second hit inside the window. */
#define MGS00_DAMAGE_HIT_SUPPRESSED	0x00000001U

/* A target carrying any of these is out of reach of a cross or a link. */
#define MGS00_DAMAGE_TARGET_EXCLUDE	0x0000103cU

static inline void MGS00_DamageStateTickHitSuppression(
	MGS00_DAMAGE_STATE *damage )
{
	int remaining = ( int )damage->hitSuppressionTime ;

	if( remaining > 0 ){
		remaining -= 5 ;
		damage->hitSuppressionTime = remaining ;
		if( remaining <= 0 ){
			damage->hitSuppressionTime = 0 ;
			damage->flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
		}
	}else{
		damage->flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
	}
}

#endif
