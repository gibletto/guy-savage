#ifndef __LIBDG_SCENE_LINK_H__
#define __LIBDG_SCENE_LINK_H__

#include "../../include/mgs_type.h"

typedef struct _GS_SCENE_LINK {
	struct _GS_SCENE_LINK	*prev ;
	struct _GS_SCENE_LINK	*next ;
	u_short	flags ;
	short	priority ;
	short	frame ;
	short	reserved0e ;
} GS_SCENE_LINK ;

#endif
