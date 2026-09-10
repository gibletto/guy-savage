#ifndef MGS00_MOTION_SEQUENCE_DATA_H
#define MGS00_MOTION_SEQUENCE_DATA_H

#include "motion.h"
#include <stdint.h>

typedef struct {
	u_short time;
	u_char size;
	u_char index;
} MGS00_SEQUENCE_RECORD;

typedef struct {
	u_int code;
	u_char tableId;
	u_char maskBit;
} MGS00_SEQUENCE_EVENT;

static MT_SAR_LIST *MotionSequenceEntry( MGS00_MOTION_SEQUENCE_INSTANCE const *instance )
{
	MT_SAR_LIST *entry;
	if( instance->archive == NULL || instance->playNumber < 0 ||
		instance->playNumber >= instance->archive->n_datas ) return NULL;
	entry = &instance->archive->list[instance->playNumber];
	if( entry->data == NULL || entry->local_header_size < 0 ||
		entry->size < entry->local_header_size ||
		(uintptr_t)entry->data > UINTPTR_MAX - (u_int)entry->size ) return NULL;
	return entry;
}

static int MotionSequenceRecord( MGS00_MOTION_SEQUENCE_INSTANCE const *instance,
	u_char const *data, MGS00_SEQUENCE_RECORD *record )
{
	MT_SAR_LIST *entry = MotionSequenceEntry(instance);
	uintptr_t offset;
	if( entry == NULL || (uintptr_t)data < (uintptr_t)entry->data ) return 0;
	offset = (uintptr_t)data - (uintptr_t)entry->data;
	if( offset < (u_int)entry->local_header_size || offset > (u_int)entry->size ||
		(u_int)entry->size - offset < 2 ) return 0;
	record->time = (u_short)((u_int)data[0] | (u_int)data[1] << 8);
	record->size = record->index = 0;
	if( record->time == 0xffff ) return 1;
	if( (u_int)entry->size - offset < 4 ) return 0;
	record->size = data[2];
	record->index = data[3];
	return record->size >= 4 && record->size <= (u_int)entry->size - offset;
}

static int MotionSequenceEvent( MGS00_MOTION_SEQUENCE_INSTANCE const *instance,
	u_int index, MGS00_SEQUENCE_EVENT *event )
{
	MT_SAR_LIST *entry = MotionSequenceEntry(instance);
	u_char const *data;
	if( entry == NULL || instance->localHeader != entry->data || entry->local_header_size < 4 ||
		index >= ((u_int)entry->local_header_size - 4) / 8 ) return 0;
	data = entry->data + 4 + index * 8;
	event->code = (u_int)data[0] | (u_int)data[1] << 8 | (u_int)data[2] << 16 | (u_int)data[3] << 24;
	event->tableId = data[4];
	event->maskBit = data[5];
	return 1;
}

static int MotionSequenceStreamValid( MGS00_MOTION_SEQUENCE_INSTANCE const *instance )
{
	MGS00_SEQUENCE_RECORD record;
	u_char const *data = instance->data;
	while( MotionSequenceRecord(instance, data, &record) ){
		if( record.time == 0xffff ) return 1;
		data += record.size;
	}
	return 0;
}

#endif
