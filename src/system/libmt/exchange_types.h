#ifndef __MT_EXCHANGE_TYPES_H__
#define __MT_EXCHANGE_TYPES_H__

#include "../../include/mgs_type.h"

#define MT_EXCHANGE_LIST_MAX	256

typedef struct _MT_EXCHANGE_SOUND {
	int		se_code ;
	u_short	noise_vol ;
	u_short	flag ;
} MT_EXCHANGE_SOUND ;

typedef struct _MT_EXCHANGE_MAP {
	int	table_id ;
	int	se_code ;
} MT_EXCHANGE_MAP ;

typedef struct _MT_EXCHANGE_SELECTOR {
	int				attribute ;
	u_short			noise_vol ;
	short			map_count ;
	MT_EXCHANGE_MAP	*map ;
} MT_EXCHANGE_SELECTOR ;

typedef struct _MT_EXCHANGE_LIST {
	int					target_se_code ;
	MT_EXCHANGE_SELECTOR	*selectors ;
	u_short				selector_count ;
	u_short				use_hazard_type ;
	int					reserved0c ;
} MT_EXCHANGE_LIST ;

extern int				MT_ExchangeListCount ;
extern int				MT_ExchangeWorkCount ;
extern MT_EXCHANGE_LIST	MT_ExchangeLists[ MT_EXCHANGE_LIST_MAX ] ;

void	MT_InitExchangeSeList( void ) ;
void	MT_GetExchangeSe( MT_EXCHANGE_SOUND *result, int se_code, int table_id,
		int hazard_type, int segment_type ) ;
void	MT_ResetExchangeSeWork( void ) ;

#endif
