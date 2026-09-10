#ifndef __MGS00_JOHN_SWORD_ATTACHMENT_H__
#define __MGS00_JOHN_SWORD_ATTACHMENT_H__

#include "../../system/libdg/libdg.h"
#include "../../system/libgv/libgv.h"

u_long MGS00_JohnCreateSwordAttachment( AN_MODEL *sword,
	AN_MODEL *owner, FMATRIX *joint, FVECTOR const *position,
	FVECTOR const *rotation, u_int *attachment, int kind,
	u_int priority ) ;

void MGS00_AttachModelEffect( u_long64 handle, AN_MODEL *sourceModel,
	AN_MODEL *targetModel, FMATRIX *targetMatrices ) ;

void MGS00_JohnSwordAttachmentSetRotation( u_long64 handle,
	FVECTOR const *rotation ) ;

#endif
