#include "mgs_type.h"
#include "libgv.h"
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct _POOL_ALLOCATION {
	struct _POOL_ALLOCATION *next;
	MEM_POOL *pool;
	void *block;
	int requested;
	int size;
} POOL_ALLOCATION;

static POOL_ALLOCATION *allocations;

static int PoolRangeIsValid(void *start, void *end, u_int unit)
{
	uintptr_t first = (uintptr_t)start;
	uintptr_t last = (uintptr_t)end;
	return first != 0 && last > first && last - first <= INT_MAX &&
		last - first >= sizeof(MEM_POOL_TAG) &&
		first % __alignof(MEM_POOL_TAG) == 0 &&
		last % __alignof(MEM_POOL_TAG) == 0 &&
		unit >= sizeof(MEM_POOL_TAG) && unit <= INT_MAX &&
		unit % __alignof(MEM_POOL_TAG) == 0;
}

static int PoolIsValid(const MEM_POOL *pool)
{
	const MEM_POOL_TAG *tag;
	const POOL_ALLOCATION *allocation;
	uintptr_t first, previous;
	uint64_t total = 0;

	if (!pool || !PoolRangeIsValid(pool->top, pool->bottom, pool->unit) ||
		pool->freeList.size != 0)
		return 0;
	first = (uintptr_t)pool->top;
	previous = (uintptr_t)pool->bottom;
	for (tag = pool->freeList.next; tag; tag = tag->next) {
		uintptr_t address = (uintptr_t)tag;
		if (address < first || address >= previous ||
			previous - address < sizeof(*tag) ||
			address % __alignof(MEM_POOL_TAG) != 0)
			return 0;
		if (tag->size < (int)sizeof(*tag) ||
			(uintptr_t)tag->size > previous - address)
			return 0;
		total += tag->size;
		previous = address;
	}
	for (allocation = allocations; allocation; allocation = allocation->next)
		if (allocation->pool == pool)
			total += allocation->size;
	return total == (uintptr_t)pool->bottom - first;
}

void MEM_MlInit(MEM_POOL *pool, char const *name, void *start, void *end, u_int unit)
{
	POOL_ALLOCATION **link;
	MEM_POOL_TAG *tag;
	if (!pool || !PoolRangeIsValid(start, end, unit))
		return;
	link = &allocations;
	while (*link) {
		POOL_ALLOCATION *allocation = *link;
		if (allocation->pool == pool) {
			*link = allocation->next;
			free(allocation);
		} else {
			link = &allocation->next;
		}
	}
	pool->name = name;
	pool->top = start;
	pool->bottom = end;
	pool->unit = unit;
	tag = (MEM_POOL_TAG *)start;
	tag->next = NULL;
	tag->size = (int)((uintptr_t)end - (uintptr_t)start);
	pool->freeList.next = tag;
	pool->scan = tag;
	pool->freeList.size = 0;
}

void *MEM_MlMalloc(MEM_POOL *pool, int size)
{
	MEM_POOL_TAG *tag, *previous;
	POOL_ALLOCATION *allocation;
	uint64_t rounded;
	u_int minimum;
	if (size <= 0 || !PoolIsValid(pool))
		return NULL;
	rounded = ((uint64_t)(u_int)size + pool->unit - 1) / pool->unit * pool->unit;
	if (rounded > INT_MAX)
		return NULL;
	minimum = pool->unit < 16 ? 16 : pool->unit;
	previous = &pool->freeList;
	for (tag = previous->next; tag; previous = tag, tag = tag->next) {
		int remainder;
		int actual;
		void *block;
		if (tag->size < (int)rounded)
			continue;
		remainder = tag->size - (int)rounded;
		if (remainder == (int)minimum)
			continue;
		actual = remainder < (int)minimum ? tag->size : (int)rounded;
		block = remainder < (int)minimum ? (void *)tag :
			(void *)((char *)tag + remainder);
		allocation = malloc(sizeof(*allocation));
		if (!allocation)
			return NULL;
		allocation->pool = pool;
		allocation->block = block;
		allocation->requested = size;
		allocation->size = actual;
		allocation->next = allocations;
		if (remainder < (int)minimum)
			previous->next = tag->next;
		else
			tag->size = remainder;
		memcpy(block, &actual, sizeof(actual));
		allocations = allocation;
		return block;
	}
	DBG_Printf("MlMalloc:NO MEMORY %d\n", (int)rounded);
	return NULL;
}

void MEM_MlFree(MEM_POOL *pool, void *block, int size)
{
	POOL_ALLOCATION **link = &allocations;
	POOL_ALLOCATION *allocation;
	MEM_POOL_TAG *tag, *previous, *released, *before;
	uintptr_t address = (uintptr_t)block;
	if (!pool || !block || size <= 0)
		return;
	while (*link && ((*link)->pool != pool || (*link)->block != block))
		link = &(*link)->next;
	allocation = *link;
	if (!allocation || (size != allocation->requested && size != allocation->size) ||
		!PoolIsValid(pool))
		return;
	size = allocation->size;
	previous = &pool->freeList;
	for (tag = previous->next; tag && (uintptr_t)tag > address; tag = tag->next)
		previous = tag;
	released = (MEM_POOL_TAG *)block;
	if (previous != &pool->freeList && address + size == (uintptr_t)previous) {
		released->next = previous->next;
		released->size = previous->size + size;
		before = &pool->freeList;
		while (before->next != previous)
			before = before->next;
		before->next = released;
	} else {
		released->next = tag;
		released->size = size;
		previous->next = released;
	}
	if (tag && (uintptr_t)tag + tag->size == address) {
		before = &pool->freeList;
		tag->size += released->size;
		while (before->next != released)
			before = before->next;
		before->next = tag;
	}
	*link = allocation->next;
	free(allocation);
}
