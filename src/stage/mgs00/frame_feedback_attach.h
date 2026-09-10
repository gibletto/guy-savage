#ifndef __MGS00_FRAME_FEEDBACK_ATTACH_H__
#define __MGS00_FRAME_FEEDBACK_ATTACH_H__

#include "../../system/libdg/libdg.h"

typedef struct _MGS00_ATTACHED_MODEL {
	AN_MODEL	*model ;
	FMATRIX		*matrixBase ;
	u_int		flags ;
	u_int		reserved0c ;
} MGS00_ATTACHED_MODEL ;

#ifdef __cplusplus
extern "C" {
#endif

MGS00_ATTACHED_MODEL *MGS00_AttachModelCreate( u_int modelId,
	int jointCount, int const *jointIds, u_int omitMask, int flags ) ;
int MGS00_AttachModelLinkCount( void ) ;
u_char *MGS00_AttachModelLinkMap( void ) ;
void MGS00_AttachModelDestroy( MGS00_ATTACHED_MODEL *attach ) ;
void MGS00_AttachModelUpdateAll( MGS00_ATTACHED_MODEL *attach,
	FMATRIX *matrix ) ;
void MGS00_AttachModelUpdate( MGS00_ATTACHED_MODEL *attach,
	int selected, FMATRIX *matrix ) ;

int MGS00_AttachModelResolveJoint( AN_MODEL const *model, int sourceIndex ) ;

#ifdef __cplusplus
}
#endif

#endif
