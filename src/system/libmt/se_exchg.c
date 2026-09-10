#include "mgs_type.h"
#include "libmt.h"

int				MT_ExchangeListCount ;
int				MT_ExchangeWorkCount ;
MT_EXCHANGE_LIST	MT_ExchangeLists[ MT_EXCHANGE_LIST_MAX ] ;

void MT_InitExchangeSeList( void )
{
	MT_ExchangeListCount = 0 ;
}

void MT_GetExchangeSe( MT_EXCHANGE_SOUND *result, int se_code, int table_id,
	int hazard_type, int segment_type )
{
	MT_EXCHANGE_LIST		*list ;
	MT_EXCHANGE_SELECTOR	*selector ;
	MT_EXCHANGE_MAP			*map ;
	int						attribute ;
	int						i ;

	result->se_code = se_code ;
	result->noise_vol = 0 ;
	result->flag = 0 ;

	list = MT_ExchangeLists ;
	for( i = 0 ; i < MT_ExchangeListCount ; i++, list++ ){
		if( list->target_se_code == se_code ) break ;
	}
	if( i == MT_ExchangeListCount ) return ;

	attribute = hazard_type ;
	if( list->use_hazard_type == 0 ){
		attribute = segment_type ;
	}

	selector = list->selectors ;
	for( i = 0 ; i < list->selector_count ; i++, selector++ ){
		if( selector->attribute == attribute ) break ;
	}
	if( i == list->selector_count ) return ;

	map = selector->map ;
	for( i = 0 ; i < selector->map_count ; i++, map++ ){
		if( map->table_id == table_id ) break ;
	}
	if( i == selector->map_count ){
		map = selector->map ;
	}

	result->se_code = map->se_code ;
	result->noise_vol = selector->noise_vol ;
	result->flag = 0 ;
}

void MT_ResetExchangeSeWork( void )
{
	MT_ExchangeWorkCount = 0 ;
}
