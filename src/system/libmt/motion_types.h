#ifndef __MT_MOTION_TYPES_H__
#define __MT_MOTION_TYPES_H__

#include "../../include/mgs_type.h"

#define MT_MAR_MAGIC		0x7261744d
#define MT_FAR_MAGIC		0x00b1e4d3
#define MT_FPK_MAGIC		0x008cd9d7
#define MT_MAR_SPLIT_TABLES	0x00010000
#define MT_RESOURCE_RESIDENT	0x80000000u

typedef struct _MT3_FILE_HEADER {
	int		name_id ;
	int		flag ;
	int		motion_base_tick ;
	int		motion_length ;
	short	*archives_data ;
	int		archives_size ;
	int		rot_units ;

	u_int	joint_stream_mask[ 4 ] ;
	u_char	track_bits[ 4 ] ;
	int		root_offset ;
	int		move_offset ;
	int		turn_offset ;
	int		fix_offset ;
	int const *joint_offsets ;
} MT3_FILE_HEADER ;

/* MT3_FILE_HEADER.flag: which optional tracks the motion file carries.
   Names and values are the ones MGS2's fmt_mtn.h uses for the same format. */
#define MT3_FLAG_MOVE_PART	0x00000001	/* root translation track */
#define MT3_FLAG_ROT_PART	0x00000002	/* per-joint rotation track */
#define MT3_FLAG_FIX_PART	0x00000004	/* fixed-joint track */
#define MT3_FLAG_TURN_PART	0x00000008	/* direction-change track */
#define MT3_FLAG_ROOT_PART	0x00000010	/* trajectory (root) track */
#define MT3_FLAG_MOVE2_PART	0x00000020	/* compressed translation track */
#define MT3_FLAG_TRANS_PART	0x00000040	/* per-joint translation track */
#define MT3_FLAG_TYPE_MASK	0x00ff0000	/* skeleton-type selector */
#define MT3_FLAG_TYPE_01	0x00010000	/* upper/lower body split */

typedef struct _MT_ROOT_KEY {
	u_short duration ;
	short deltaX, height, deltaZ ;
} MT_ROOT_KEY ;

typedef struct _MT_ROOT_TRACK {
	MT_ROOT_KEY const *keys ;
	int count ;
} MT_ROOT_TRACK ;

typedef struct _MT_MAR_ENTRY {
	MT3_FILE_HEADER	*addr ;
	int				name_id ;
} MT_MAR_ENTRY ;

typedef struct _MT_MAR_HEADER {
	int			mar_id ;
	int			joints ;
	int			n_motion ;
	int			header_size ;
	u_int			flags ;
	u_int			*joint_table ;
	u_int			*trans_table ;
	MT_MAR_ENTRY	*data_table ;
} MT_MAR_HEADER ;

typedef struct _MT_SAR_LIST {
	int	id ;
	u_char	*data ;
	int	size ;
	int	local_header_size ;
} MT_SAR_LIST ;

typedef struct _MT_SAR_HEADER {
	int			format_id ;
	int			n_datas ;
	int			data_size ;
	MT_SAR_LIST	*list ;
} MT_SAR_HEADER ;

#ifdef __cplusplus
extern "C" {
#endif

MT_MAR_HEADER	*MT_GetMotionArchives( int motion_id ) ;
MT_SAR_HEADER *MT_GetSequenceArchive( u_int resource_id ) ;
int	MT_HasRootTrack( MT3_FILE_HEADER const *file ) ;
MT_ROOT_TRACK MT_GetRootTrack( MT3_FILE_HEADER const *file ) ;
int	MT_LoadMar( void *data, u_int id, int mode, u_int size ) ;
int	MT_LoadSar( void *data, u_int id, int mode, u_int size ) ;
int	MT_LoadFar( void *data, u_int id, int mode, u_int size ) ;
void	MT_Initialize( void ) ;

#ifdef __cplusplus
}
#endif

#endif
