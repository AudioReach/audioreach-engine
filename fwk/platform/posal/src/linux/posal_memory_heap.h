/* =========================================================================
 * \file posal_memory_heap.h
 * Portable Memory Heap Manager Header
 * Adapted for APPS processor from DSP memheap implementation
 * ========================================================================= */

/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MEMHEAP_PORTABLE_H
#define MEMHEAP_PORTABLE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "posal_mutex.h"

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Constants and Macros
 * ========================================================================= */

#define kBlockFree 1
#define kBlockUsed 0
#define kLastBlock 1
#define kStartBlock 1

#define MAX_HEAP_INIT 28
#define MEM_HEAP_SECTIONS_MAX 32
#define MIN_HEAP_SIZE_FOR_BINS (128 * 1024)

#define MEMHEAP2_BIN_COUNT 32

#define MEMHEAP2_BINSIZE0    32
#define MEMHEAP2_BINSIZE1    64
#define MEMHEAP2_BINSIZE2    96
#define MEMHEAP2_BINSIZE3    128
#define MEMHEAP2_BINSIZE4    160
#define MEMHEAP2_BINSIZE5    192
#define MEMHEAP2_BINSIZE6    224
#define MEMHEAP2_BINSIZE7    256
#define MEMHEAP2_BINSIZE8    512
#define MEMHEAP2_BINSIZE9    768
#define MEMHEAP2_BINSIZE10   1024
#define MEMHEAP2_BINSIZE11   1536
#define MEMHEAP2_BINSIZE12   2048
#define MEMHEAP2_BINSIZE13   3072
#define MEMHEAP2_BINSIZE14   4096
#define MEMHEAP2_BINSIZE15   6144
#define MEMHEAP2_BINSIZE16   8192
#define MEMHEAP2_BINSIZE17   12288
#define MEMHEAP2_BINSIZE18   16384
#define MEMHEAP2_BINSIZE19   24576
#define MEMHEAP2_BINSIZE20   32768
#define MEMHEAP2_BINSIZE21   49152
#define MEMHEAP2_BINSIZE22   65536
#define MEMHEAP2_BINSIZE23   98304
#define MEMHEAP2_BINSIZE24   131072
#define MEMHEAP2_BINSIZE25   196608
#define MEMHEAP2_BINSIZE26   262144
#define MEMHEAP2_BINSIZE27   393216
#define MEMHEAP2_BINSIZE28   524288
#define MEMHEAP2_BINSIZE29   786432
#define MEMHEAP2_BINSIZE30   1048576
#define MEMHEAP2_BINSIZE31   0xFFFFFFFF

#define kUseLegacyImpl 0x0
#define kUseBINsImpl   0x1

#define MEM_STATE_ADD_MEM_DEFAULT    0
#define MEM_STATE_ADD_MEM_REQUESTED  1

#define MEM_STATUS_SUCCESS 0
#define MEM_STATUS_FAILED  1

#define MEM_HEAP_DEFAULT_LOW_THRESHOLD  (64 * 1024)
#define MEM_HEAP_DEFAULT_HIGH_THRESHOLD (128 * 1024)

#ifndef MEMHEAP_ASSERT
#define MEMHEAP_ASSERT(cond, heap, ptr) \
    do { if (!(cond)) abort(); } while(0)
#endif

#ifndef MEMHEAP_ASSERT_RETURN
#define MEMHEAP_ASSERT_RETURN(cond, heap, ptr) \
    do { if (!(cond)) return 0; } while(0)
#endif

/* =========================================================================
 * Type Definitions
 * ========================================================================= */

typedef struct mem_heap_struct mem_heap_type;
typedef struct mem_block_header_struct mem_block_header_type;

struct mem_block_header_struct {
    uint32_t forw_offset;
    uint8_t free_flag;
    uint8_t last_flag;
    uint8_t start_flag;
    uint8_t section_index;
    uint16_t extra;
    uint16_t header_guard;
};

typedef struct {
    uint32_t freeBlock_frdOff;
    uint32_t pad;
} frd_Offset_info;

typedef struct freeBlockList_struct {
    mem_block_header_type freeBlock;
    struct freeBlockList_struct *nextPtr;
} freeBlockList;

#define MEMHEAP_MIN_BLOCK_SIZE \
    ((sizeof(freeBlockList) + 15U) & ~(size_t)15U)
#define kMinChunkSize MEMHEAP_MIN_BLOCK_SIZE

#define MEMHEAP_HEADER_SIZE kMinChunkSize

typedef struct {
    freeBlockList *firstNode;
    freeBlockList *lastNode;
    uint32_t totalNodes;
    uint32_t binToUSeForMalloc;
} binStruct;

typedef struct {
    void *start_addr;
    void *unaligned_start;
    mem_block_header_type *last_block;
    uint32_t size;
    uint32_t num_used;
} mem_heap_section;

typedef void (*mem_allocator_failed_proc_type)(mem_heap_type *heap_ptr, size_t request_size);
typedef void (*mem_lock_fnc_type)(void *ptr);
typedef void (*mem_free_fnc_type)(void *ptr);
typedef void (*memheap_warning_low_func_type)(mem_heap_type *heap_ptr);
typedef void (*memheap_section_free_func_type)(mem_heap_type *heap_ptr, void *section_start, uint32_t section_size);

struct mem_heap_struct {
    uint32_t magic_num;
    uint16_t magic_num_index;
    uint16_t magic_num_free;
    uint16_t magic_num_used;
    mem_block_header_type *first_block;
    mem_block_header_type *next_block;
    uint32_t total_blocks;
    uint64_t total_bytes;
    uint64_t used_bytes;
    uint64_t max_used;
    uint64_t max_request;
    uint32_t largest_free_block;
    mem_heap_section sections[MEM_HEAP_SECTIONS_MAX];
    uint16_t number_of_sections;
    uint16_t number_of_free_sections;
    uint32_t legacy_check;
    binStruct BIN[MEMHEAP2_BIN_COUNT];
    mem_allocator_failed_proc_type fail_fnc_ptr;
    mem_lock_fnc_type lock_fnc_ptr;
    mem_free_fnc_type free_fnc_ptr;
    memheap_warning_low_func_type mem_low_func_ptr;
    memheap_section_free_func_type sect_free_func_ptr;
    uint32_t low_mem_block_size;
    uint32_t high_mem_block_size;
    uint32_t state_add_sections;
    uint32_t mem_alloc_add_section_tid;
    posal_mutex_t memheap_crit_sect;
    void *incomingBlock;
};

typedef struct {
    size_t current_block_count;
    size_t used_blocks;
    size_t header_bytes;
    size_t used_bytes;
    size_t free_bytes;
    size_t wasted_bytes;
    size_t largest_free_block;
    size_t total_physical_bytes;
    size_t max_logical_used;
    size_t max_logical_request;
} mem_heap_totals_type;

typedef struct {
    const mem_heap_type *mAllocator;
    mem_block_header_type *mBlock;
    unsigned int section_index;
} mem_heap_block_iterator_type;

/* =========================================================================
 * Function Prototypes
 * ========================================================================= */

void mem_init_heap(
    mem_heap_type *heap_ptr,
    void *heap_mem_ptr,
    unsigned long heap_mem_size,
    mem_allocator_failed_proc_type fail_fnc_ptr
);

void mem_deinit_heap(mem_heap_type *heap_ptr);

void *mem_malloc(mem_heap_type *heap_ptr, size_t size);
void *mem_calloc(mem_heap_type *heap_ptr, size_t elt_count, size_t elt_size);
void *mem_realloc(mem_heap_type *heap_ptr, void *ptr, size_t size);
void *mem_memalign(mem_heap_type *heap_ptr, size_t block_size, size_t size);
void mem_free(mem_heap_type *heap_ptr, void *ptr);

size_t mem_heap_used(mem_heap_type *heap_ptr);
size_t mem_heap_overhead(mem_heap_type *heap_ptr);
size_t mem_heap_consumed(mem_heap_type *heap_ptr);
void mem_heap_get_totals(mem_heap_type *heap_ptr, mem_heap_totals_type *totals);

void mem_heap_add_section(
    mem_heap_type *heap_ptr,
    void *section_start,
    unsigned long section_size
);

void mem_heap_block_iterator_init(
    mem_heap_block_iterator_type *block_iter_ptr,
    const mem_heap_type *heap_ptr
);

void mem_heap_block_iterator_reset(mem_heap_block_iterator_type *block_iter_ptr);

int mem_heap_block_iterator_next(
    mem_heap_block_iterator_type *block_iter_ptr,
    mem_block_header_type *out_block_ptr,
    int fake_free_coalesced
);

unsigned int findLargestBlockSize(mem_heap_type *heap_ptr);

#ifdef __cplusplus
}
#endif

#endif /* MEMHEAP_PORTABLE_H */