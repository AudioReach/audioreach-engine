/* =========================================================================
 * \file posal_memory_heap.c
 * Portable Memory Heap Manager Implementation
 * Core heap management logic adapted from DSP memheap.c
 * ========================================================================= */

/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "posal_memory_heap.h"
#include "ar_msg.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* =========================================================================
 * Global Variables
 * ========================================================================= */

static posal_mutex_t global_lock;
static pthread_once_t mem_heap_global_once = PTHREAD_ONCE_INIT;
static uint32_t magic_num[MAX_HEAP_INIT];
static uint16_t magic_num_index_array[MAX_HEAP_INIT];
static uint16_t magic_num_index = 0;
static mem_heap_type *heap_ptr_table[MAX_HEAP_INIT];

/* =========================================================================
 * Macros
 * ========================================================================= */

 /* Type compatibility definitions */
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef int32_t int32;

/* Constants */
#define UINT_32_MAX_VAL UINT32_MAX
#define TRUE 1
#define FALSE 0

/* Stub for missing global heap */
static mem_heap_type amss_mem_heap_stub;
mem_heap_type *amss_mem_heap = &amss_mem_heap_stub;

/* Stub for missing allocator failed hook */
mem_allocator_failed_proc_type mem_allocator_failed_hook = NULL;

/* Stub mutex for global critical section */
static posal_mutex_t mem_heap_critical_section;

/* Helper function stubs */
static inline int os_is_in_irq_mode(void) { return 0; }
static inline int mem_heap_callable_by_isr(mem_heap_type *heap_ptr) { (void)heap_ptr; return 0; }
static inline void __wrap_free(void *ptr) { free(ptr); }
static uint32_t mem_heap_get_thread_id(void)
{
    return (uint32_t)(uintptr_t)pthread_self();
}
static inline unsigned int TCB_SELF(void) { return (unsigned int)mem_heap_get_thread_id(); }
static inline unsigned int qurt_getpid(void) { return (unsigned int)mem_heap_get_thread_id(); }

#define ERR_FATAL(fmt, ...) do { fprintf(stderr, "FATAL: " fmt "\n", ##__VA_ARGS__); abort(); } while(0)
#define MEM_HEAP_CALLER_ADDRESS(level, caller, pid) do { *(caller) = 0; *(pid) = qurt_getpid(); } while(0)

#define BEGIN_CRITICAL_SECTION(heap) \
    do { \
        if ((heap)->lock_fnc_ptr) \
            (heap)->lock_fnc_ptr(heap); \
    } while (0)

#define END_CRITICAL_SECTION(heap) \
    do { \
        if ((heap)->free_fnc_ptr) \
            (heap)->free_fnc_ptr(heap); \
    } while (0)

#define MEM_GLOBAL_LOCK() \
    do { \
        pthread_once(&mem_heap_global_once, mem_heap_global_init); \
        posal_mutex_lock(global_lock); \
    } while (0)
#define MEM_GLOBAL_UNLOCK() posal_mutex_unlock(global_lock)

#define OVERFLOW_CHECK(elt_count, elt_size) \
    ((elt_count) == 0 || (elt_size) == 0 || \
     (elt_count) <= (SIZE_MAX / (elt_size)))

#define BOUNDARY_CHECK_SECTIONS(block, heap) \
    (((block)->section_index < MEM_HEAP_SECTIONS_MAX) && \
     ((heap)->sections[(block)->section_index].start_addr != NULL) && \
     ((char *)(block) >= (char *)(heap)->sections[(block)->section_index].start_addr) && \
     ((char *)(block) < ((char *)(heap)->sections[(block)->section_index].start_addr + \
                         (heap)->sections[(block)->section_index].size)))

#define FRD_OFFSET_CHECK_SECTIONS(block, heap) \
    (((block)->section_index < MEM_HEAP_SECTIONS_MAX) && \
     ((heap)->sections[(block)->section_index].start_addr != NULL) && \
     ((char *)(block) >= (char *)(heap)->sections[(block)->section_index].start_addr) && \
     (((char *)(block) + (block)->forw_offset) <= \
      ((char *)(heap)->sections[(block)->section_index].start_addr + \
       (heap)->sections[(block)->section_index].size)))

#define FOOTER_FRD_OFFSET_CHECK_SECTIONS(block, heap, offset) \
    (((block)->section_index < MEM_HEAP_SECTIONS_MAX) && \
     ((heap)->sections[(block)->section_index].start_addr != NULL) && \
     (((char *)(block) - (offset)) >= \
      (char *)(heap)->sections[(block)->section_index].start_addr))

/* Guard byte macros - use dedicated header_guard field */
#define ADD_GUARD_BYTES_TO_FREE_HEADER(magic, block) \
    do { (block)->header_guard = (magic); } while(0)

#define ADD_GUARD_BYTES_TO_USED_HEADER(magic, block) \
    do { (block)->header_guard = (magic); } while(0)

#define INTEGRITY_CHECK_ON_FREE_HEADER(magic, block) \
    ((block)->header_guard != (magic))

#define INTEGRITY_CHECK_ON_USED_HEADER(magic, block) \
    ((block)->header_guard != (magic))

#define NEXT_BLOCK_SIZE(temp) \
    ((temp)->nextPtr ? (temp)->nextPtr->freeBlock.forw_offset : 0)

/* Forward declarations */
void mem_init_block_header(mem_block_header_type *block_ptr, size_t size, mem_heap_type *heap_ptr);
void memheap_copy_frd_offset_at_end(mem_block_header_type *mem_block, mem_heap_type *heap_ptr);
mem_block_header_type *mem_find_free_block(mem_heap_type *heap_ptr, size_t size_needed);
unsigned long mem_get_block_logical_size(const mem_block_header_type *block_ptr, mem_heap_type *heap_ptr);
void mem_heap_remove_section(mem_heap_type *heap_ptr, unsigned int section_index);
unsigned int findLargestBlockSize(mem_heap_type *heap_ptr);

/* =========================================================================
 * Helper Functions
 * ========================================================================= */

static void mem_heap_global_init(void)
{
    uint16_t i;

    if (AR_EOK != posal_mutex_create(&global_lock, POSAL_HEAP_DEFAULT)) {
        ERR_FATAL("Failed to create heap global mutex");
    }

    if (AR_EOK != posal_mutex_create(&mem_heap_critical_section, POSAL_HEAP_DEFAULT)) {
        ERR_FATAL("Failed to create heap critical-section mutex");
    }

    for (i = 0; i < MAX_HEAP_INIT; i++) {
        magic_num_index_array[i] = i;
    }
}

static void mem_heap_get_random_num(void *random_ptr, int random_len)
{
    /* Simple random number generation for guard bytes */
    if (random_len == 4) {
        uint32_t *ran_num = (uint32_t *)random_ptr;
        *ran_num = (uint32_t)rand() | 0xABCD0000;
    } else if (random_len == 2) {
        uint16_t *ran_num = (uint16_t *)random_ptr;
        *ran_num = (uint16_t)rand() | 0xAB00;
    }
}

static void mem_heap_enter_crit_sect(void *ptr)
{
    posal_mutex_lock(((mem_heap_type *)ptr)->memheap_crit_sect);
}

static void mem_heap_leave_crit_sect(void *ptr)
{
    posal_mutex_unlock(((mem_heap_type *)ptr)->memheap_crit_sect);
}

/*===========================================================================*/
/*!
    @brief
    Determines a bin number for the given value.

    @detail
    This function is effectivly an opened up binary search algorithm hard
    coded for 32 values, with the exception that it looks for the
    closest match without going over instead of the exact match.  This
    function is large but extremely fast, speed is much more important here
    than size.
    With the given value, it finds a bin number that this value
    should fall into. It does that by:
    (1) compare the value with the BIN in the center, therefore BIN15
        out of BIN0 to BIN31,
    (2) if the value is less than (or equal to) BIN15, it compares the value
        with the center bin with lower half of the bins, therefore, BIN7
        out of BIN0 to BIN15.
    (3) if the value is greater than BIN15 in the step (1), it compares
        the value with the center bin with higher half of the bins,
        therefore, BIN23 outof BIN16 to BIN31.
    (4) this process of binary search continues until it determines the
        bin number.

    @return
    bin number (0 - 31)
*/
/*=========================================================================*/
static unsigned long memheap_find_bin
(
  unsigned long value   /*!< value to be determined for bin assignment */
)
{
  /*! @brief bin number to return
  */
  unsigned long bin;

  /*-----------------------------------------------------------------------*/

  if (value <= MEMHEAP2_BINSIZE15)
  {
    if (value <= MEMHEAP2_BINSIZE7)
    {
      if (value <= MEMHEAP2_BINSIZE3)
      {
        if (value <= MEMHEAP2_BINSIZE1)
        {
          if (value <= MEMHEAP2_BINSIZE0)
          {
            bin = 0;
          }
          else /* value > MEMHEAP2_BINSIZE0 */
          {
            bin = 1;
          }
        }
        else   /* value > MEMHEAP2_BINSIZE1 */
        {
          if (value <= MEMHEAP2_BINSIZE2)
          {
            bin = 2;
          }
          else /* value > MEMHEAP2_BINSIZE2 */
          {
            bin = 3;
          }
        }
      }
      else     /* value > MEMHEAP2_BINSIZE3 */
      {
        if (value <= MEMHEAP2_BINSIZE5)
        {
          if (value <= MEMHEAP2_BINSIZE4)
          {
            bin = 4;
          }
          else /* value > MEMHEAP2_BINSIZE4 */
          {
            bin = 5;
          }
        }
        else   /* value > MEMHEAP2_BINSIZE5 */
        {
          if (value <= MEMHEAP2_BINSIZE6)
          {
            bin = 6;
          }
          else /* value > MEMHEAP2_BINSIZE6 */
          {
            bin = 7;
          }
        }
      }
    }
    else       /* value > MEMHEAP2_BINSIZE7 */
    {
      if (value <= MEMHEAP2_BINSIZE11)
      {
        if (value <= MEMHEAP2_BINSIZE9)
        {
          if (value <= MEMHEAP2_BINSIZE8)
          {
            bin = 8;
          }
          else /* value > MEMHEAP2_BINSIZE8 */
          {
            bin = 9;
          }
        }
        else   /* value > MEMHEAP2_BINSIZE9 */
        {
          if (value <= MEMHEAP2_BINSIZE10)
          {
            bin = 10;
          }
          else /* value > MEMHEAP2_BINSIZE10 */
          {
            bin = 11;
          }
        }
      }
      else     /* value > MEMHEAP2_BINSIZE11 */
      {
        if (value <= MEMHEAP2_BINSIZE13)
        {
          if (value <= MEMHEAP2_BINSIZE12)
          {
            bin = 12;
          }
          else /* value > MEMHEAP2_BINSIZE12 */
          {
            bin = 13;
          }
        }
        else   /* value > MEMHEAP2_BINSIZE13 */
        {
          if (value <= MEMHEAP2_BINSIZE14)
          {
            bin = 14;
          }
          else /* value > MEMHEAP2_BINSIZE14 */
          {
            bin = 15;
          }
        }
      }
    }
  }
  else         /* value > MEMHEAP2_BINSIZE15 */
  {
    if (value <= MEMHEAP2_BINSIZE23)
    {
      if (value <= MEMHEAP2_BINSIZE19)
      {
        if (value <= MEMHEAP2_BINSIZE17)
        {
          if (value <= MEMHEAP2_BINSIZE16)
          {
            bin = 16;
          }
          else /* value > MEMHEAP2_BINSIZE16 */
          {
            bin = 17;
          }
        }
        else   /* value > MEMHEAP2_BINSIZE17 */
        {
          if (value <= MEMHEAP2_BINSIZE18)
          {
            bin = 18;
          }
          else /* value > MEMHEAP2_BINSIZE18 */
          {
            bin = 19;
          }
        }
      }
      else     /* value > MEMHEAP2_BINSIZE19 */
      {
        if (value <= MEMHEAP2_BINSIZE21)
        {
          if (value <= MEMHEAP2_BINSIZE20)
          {
            bin = 20;
          }
          else /* value > MEMHEAP2_BINSIZE20 */
          {
            bin = 21;
          }
        }
        else   /* value > MEMHEAP2_BINSIZE21 */
        {
          if (value <= MEMHEAP2_BINSIZE22)
          {
            bin = 22;
          }
          else /* value > MEMHEAP2_BINSIZE22 */
          {
            bin = 23;
          }
        }
      }
    }
    else       /* value > MEMHEAP2_BINSIZE23 */
    {
      if (value <= MEMHEAP2_BINSIZE27)
      {
        if (value <= MEMHEAP2_BINSIZE25)
        {
          if (value <= MEMHEAP2_BINSIZE24)
          {
            bin = 24;
          }
          else /* value > MEMHEAP2_BINSIZE24 */
          {
            bin = 25;
          }
        }
        else   /* value > MEMHEAP2_BINSIZE25 */
        {
          if (value <= MEMHEAP2_BINSIZE26)
          {
            bin = 26;
          }
          else /* value > MEMHEAP2_BINSIZE26 */
          {
            bin = 27;
          }
        }
      }
      else     /* value > MEMHEAP2_BINSIZE27 */
      {
        if (value <= MEMHEAP2_BINSIZE29)
        {
          if (value <= MEMHEAP2_BINSIZE28)
          {
            bin = 28;
          }
          else /* value > MEMHEAP2_BINSIZE28 */
          {
            bin = 29;
          }
        }
        else   /* value > MEMHEAP2_BINSIZE29 */
        {
          if (value <= MEMHEAP2_BINSIZE30)
          {
            bin = 30;
          }
          else /* value > MEMHEAP2_BINSIZE30 */
          {
            bin = 31;
          }
        }
      }
    }
  }

  return bin;
} /* memheap_find_bin() */

/*===========================================================================
FUNCTION init_binToUSeForMalloc

DESCRIPTION
   this function will initialize all of the BINs in a heap to the default bin no.
   with the highest bin available in the heap at the time of mem_init_heap.
   So initially for malloc this is the bin its going to use.

===========================================================================*/
void init_binToUSeForMalloc(
  mem_heap_type             *heap_ptr,
  mem_block_header_type     *mem_block
)
{
  unsigned long bin = memheap_find_bin(mem_block->forw_offset);
  int i;
  for( i = bin; i >= 0 ; i-- )
  {
     heap_ptr->BIN[i].binToUSeForMalloc = bin;
  }
  /*intiate the remaining bins with 0s */
  /*if (bin < MEMHEAP2_BIN_COUNT -1 )
  {
     for( i = bin + 1; i >= MEMHEAP2_BIN_COUNT -1 ; i++ )
     {
       heap_ptr->BIN[bin + i].binToUSeForMalloc = 0;
       i++;
     }
  }*/
}

/*===========================================================================
FUNCTION bin_active

DESCRIPTION
   this function will update the binToUSeForMalloc of each applicable BIN of the heap,
   whenever new bin is active

===========================================================================*/
static void bin_active(
  mem_heap_type             *heap_ptr,
  unsigned long             binNo
)
{
  int i = binNo;
  /*do the first iteration for the newly active BIN as it has freeBlock (firstNode is not NULL)*/
  heap_ptr->BIN[i].binToUSeForMalloc = binNo;
  i--;
  while( i >= 0)
  {
    if( !(heap_ptr->BIN[i].firstNode) )
    {
      heap_ptr->BIN[i].binToUSeForMalloc = binNo;
    }
    else{
      break;
    }
    i--;
  }
}

/*===========================================================================
FUNCTION bin_deactive

DESCRIPTION
   this function will update the binToUSeForMalloc of each applicable BIN of the heap,
   whenever new bin is deactivate , means there is no free block that the bin holds
   and hence we cannot use the bin to allocate memory.

===========================================================================*/
static void bin_deactive(
  mem_heap_type             *heap_ptr,
  unsigned long             binNo
)
{
  int i = binNo;
  if((binNo+1) < MEMHEAP2_BIN_COUNT)
  {
    while((i >= 0)&&(heap_ptr->BIN[i].binToUSeForMalloc == binNo)){
      heap_ptr->BIN[i].binToUSeForMalloc = heap_ptr->BIN[binNo+1].binToUSeForMalloc;
      i--;
    }
  }
}

/*===========================================================================
FUNCTION memheap_addNodeToBin

DESCRIPTION:
     This function adds the free memory block into the apropriate bin

===========================================================================*/
void memheap_addNodeToBin(mem_heap_type *heap_ptr, void *freeBlock)
{

  unsigned long  binNo = memheap_find_bin(((mem_block_header_type*)freeBlock)->forw_offset);
  uint16 * pblk = NULL;

  mem_block_header_type *block = (mem_block_header_type*)freeBlock;

  binStruct *binToUpdate = &heap_ptr->BIN[binNo];

  if(binToUpdate->firstNode){
    freeBlockList tempFreeBlock = {{0},0};
    freeBlockList *temp;

    tempFreeBlock.nextPtr = binToUpdate->firstNode;
    temp = &tempFreeBlock;

    // search the linked list for the right location
    while((temp->nextPtr != NULL)
       && (NEXT_BLOCK_SIZE(temp) < ((mem_block_header_type*)freeBlock)->forw_offset)){
      /*sanity check for the free block in the list*/
        MEMHEAP_ASSERT(BOUNDARY_CHECK_SECTIONS((mem_block_header_type*)(temp->nextPtr), heap_ptr), heap_ptr, temp->nextPtr);
        temp = temp->nextPtr;
    }

    if(&tempFreeBlock != temp)
    {
      pblk =  (uint16*)temp;
      MEMHEAP_ASSERT(!(INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)temp)), heap_ptr, (mem_block_header_type*)temp);
    }

    if(temp->nextPtr == binToUpdate->firstNode){
     //its the firstNode in the BIN to be updated
      binToUpdate->firstNode = (freeBlockList *)freeBlock;
    }
    if(!temp->nextPtr){
       // update the lastNode
       binToUpdate->lastNode = (freeBlockList *)freeBlock;
    }

    ((freeBlockList *)freeBlock)->nextPtr = temp->nextPtr;
    temp->nextPtr = (freeBlockList *)freeBlock;
    /*update the header_guard of the temp  since the next has  changed*/
    // if(&tempFreeBlock != temp){
    //   pblk = (uint16*) temp;
    //   ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, pblk);
    // }
    if(&tempFreeBlock != temp){
    ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)temp);
    }
    binToUpdate->totalNodes = binToUpdate->totalNodes + 1;
    return;
  }else{
    binToUpdate->firstNode = (freeBlockList *)freeBlock;
    binToUpdate->lastNode = (freeBlockList *)freeBlock;
    ((freeBlockList *)freeBlock)->nextPtr = NULL;
    binToUpdate->totalNodes = 1;
    bin_active(heap_ptr, binNo);
    return;
  }

}

/*===========================================================================
FUNCTION findNRemoveFreeBlockInBINs

DESCRIPTION:
     This function find a free memory block of requested size in case if
     size_needed is not NULL else if mem_ptr is not NULL then will search for the
     memory block in the bins list ,remove it from the list and return it

===========================================================================*/
static mem_block_header_type * findNRemoveFreeBlockInBINs(
  mem_heap_type *heap_ptr,
  void *mem_ptr,
  size_t size_needed
)
{
  mem_block_header_type *answer = NULL;
  uint16 * pblk= NULL;


  if(size_needed){
    unsigned long bin = memheap_find_bin(size_needed);
    binStruct *binToSearch;
    freeBlockList tempFreeBlock = {{0},0};
    freeBlockList *temp;

    bin = heap_ptr->BIN[bin].binToUSeForMalloc;
    binToSearch = &heap_ptr->BIN[bin];

    if(binToSearch->firstNode == NULL)
    {
       return NULL;
    }

    // pblk = (uint16 *)(&((binToSearch->lastNode)->freeBlock));
    // MEMHEAP_ASSERT_RETURN(!(INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)binToSearch->lastNode))), heap_ptr, pblk);
    MEMHEAP_ASSERT_RETURN(!(INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)binToSearch->lastNode)), heap_ptr, binToSearch->lastNode);

    if(((binToSearch->lastNode)->freeBlock).forw_offset < size_needed){
      if(bin < MEMHEAP2_BIN_COUNT - 1)
      {
        bin = heap_ptr->BIN[bin + 1].binToUSeForMalloc;
        binToSearch = &heap_ptr->BIN[bin];
      }
    }
    tempFreeBlock.nextPtr = binToSearch->firstNode;
    temp = &tempFreeBlock;

    while((temp->nextPtr != NULL) && (NEXT_BLOCK_SIZE(temp) < size_needed)){
     /*sanity check for the free block in the list*/
      MEMHEAP_ASSERT_RETURN(BOUNDARY_CHECK_SECTIONS((mem_block_header_type*)(temp->nextPtr), heap_ptr), heap_ptr, temp->nextPtr);
      temp = temp->nextPtr;
    }

    if(temp->nextPtr != NULL){

      answer = (mem_block_header_type*)(temp->nextPtr);
      /* Output sanitization */
      // pblk = (uint16 *)answer;
      // MEMHEAP_ASSERT_RETURN(!(INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, pblk)), heap_ptr, pblk);
      MEMHEAP_ASSERT_RETURN(!(INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)answer)), heap_ptr, answer);
      if(answer == (mem_block_header_type*)(binToSearch->firstNode))
        binToSearch->firstNode = temp->nextPtr->nextPtr;

      if(answer == (mem_block_header_type*)(binToSearch->lastNode)){
        if((temp->freeBlock).forw_offset)
          binToSearch->lastNode = temp;
        else
          binToSearch->lastNode = NULL;
      }


      temp->nextPtr = temp->nextPtr->nextPtr;
      /*update the header_guard of the temp  since the next has  changed*/
      // if(&tempFreeBlock != temp){
      //   pblk = (uint16*) temp;
      //   ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, pblk);
      //  }
      if(&tempFreeBlock != temp){
      ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)temp);
      }
      binToSearch->totalNodes = binToSearch->totalNodes - 1;

      if(!(binToSearch->totalNodes)){
        bin_deactive(heap_ptr, bin);
      }
      /*for safe-unlinking and Output sanitization  */
     ((freeBlockList*)answer)->nextPtr = NULL;
      return answer;
    }
    else{
      return NULL;
    }


  }
  else if(mem_ptr){

    unsigned long bin = memheap_find_bin(((mem_block_header_type*)mem_ptr)->forw_offset);
    binStruct *binToSearch = &heap_ptr->BIN[bin];
    freeBlockList tempFreeBlock = {{0},0};
    freeBlockList *temp;
    tempFreeBlock.nextPtr = binToSearch->firstNode;
    temp = &tempFreeBlock;

    while((temp->nextPtr != NULL) && ((void *)temp->nextPtr != mem_ptr)){
     /*sanity check for the free block in the list*/
       MEMHEAP_ASSERT_RETURN(BOUNDARY_CHECK_SECTIONS((mem_block_header_type*)(temp->nextPtr), heap_ptr), heap_ptr, temp->nextPtr);
       temp = temp->nextPtr;
    }

    if(temp->nextPtr != NULL){
      /* Output sanitization */
      pblk = (uint16*)(temp->nextPtr);
      MEMHEAP_ASSERT_RETURN(!INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)(temp->nextPtr)), heap_ptr, (mem_block_header_type*)(temp->nextPtr));
      if(mem_ptr == (mem_block_header_type*)(binToSearch->firstNode))
        binToSearch->firstNode = temp->nextPtr->nextPtr;

      if(mem_ptr == (mem_block_header_type*)(binToSearch->lastNode)){
        if((temp->freeBlock).forw_offset)
          binToSearch->lastNode = temp;
        else
          binToSearch->lastNode = NULL;
      }

      temp->nextPtr = temp->nextPtr->nextPtr;
      /*update the header_guard of the temp  since the next has  changed*/
      // if(&tempFreeBlock != temp){
      //   pblk = (uint16*) temp;
      //   ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, pblk);
      // }
      if(&tempFreeBlock != temp){
        ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)temp);
      }
      binToSearch->totalNodes = binToSearch->totalNodes - 1;

      if(!(binToSearch->totalNodes)){
        bin_deactive(heap_ptr, bin);
      }
      /*for safe-unlinking */
      ((freeBlockList*)mem_ptr)->nextPtr = NULL;
      return mem_ptr;
    }
    else{
      // If the address of the freeblock is not found then it must assert
       MEMHEAP_ASSERT_RETURN(0, heap_ptr, mem_ptr);
    }
  }
  return NULL;
}


/*===========================================================================
FUNCTION MEM_GET_NEXT_BLOCK

DESCRIPTION
  Return the next block header in the heap for the block following the
  given one.  If the given block is the last block in the heap, return
  the first block in the heap.  Never returns NULL.

  Returns a pointer the the memory block header of the block following the given
  block (or the first block of the heap if the given block was the last
  block of the heap).

===========================================================================*/
static mem_block_header_type *mem_get_next_block
(
   const mem_heap_type         *heap_ptr,
     /*  The heap the given block belongs to -- may NOT be NULL!
     */
   const mem_block_header_type *block_ptr,
     /*  The block in the heap for which to return the following heap
         block
     */
   const unsigned int          check_next_section
)
{
   uint16 *pblk = NULL;
   mem_block_header_type *nextBlkPtr = NULL;
   uint32 forw_offset;
   int section_temp = 0;
   MEMHEAP_ASSERT_RETURN(block_ptr != NULL, heap_ptr, block_ptr);
   MEMHEAP_ASSERT_RETURN(heap_ptr != NULL, 0, block_ptr); //this may be redundent since , it a static function re-visit this for possible optimisation
   forw_offset = block_ptr->forw_offset;
   MEMHEAP_ASSERT_RETURN(forw_offset != 0, heap_ptr, block_ptr);
   MEMHEAP_ASSERT_RETURN(FRD_OFFSET_CHECK_SECTIONS(block_ptr, heap_ptr), heap_ptr, block_ptr);
   MEMHEAP_ASSERT_RETURN(!((forw_offset)%kMinChunkSize), heap_ptr, block_ptr);



   if(heap_ptr->number_of_sections > 1)
   {
      if(block_ptr->last_flag == 1)
      {
         uint16 section_number = block_ptr->section_index;

         if((check_next_section == 1) && (section_number + 1 < MEM_HEAP_SECTIONS_MAX)
            &&(heap_ptr->sections[section_number + 1].start_addr != NULL))
         {
            nextBlkPtr =heap_ptr->sections[section_number + 1].start_addr;
         }
         else if((check_next_section == 1) && (section_number + 1 < MEM_HEAP_SECTIONS_MAX) 
                && (heap_ptr->sections[section_number + 1].start_addr == NULL))
         {
            section_temp = section_number;
            while(section_temp + 1 < MEM_HEAP_SECTIONS_MAX){
               if(heap_ptr->sections[section_temp + 1].start_addr != NULL){
                  nextBlkPtr =heap_ptr->sections[section_temp + 1].start_addr;
                  break;
               }
               section_temp = section_temp+1;
            }
            /*make sure that nextBlkPtr is not NULL,
            need to set it to the section's start address ,
            if there are no more sections present after the "section_number"*/
            if(nextBlkPtr == NULL)
              nextBlkPtr = heap_ptr->sections[section_number].start_addr;
         }
         else
         {
            /*section_number was the MAX section number of the heap so need to set nextBlkPtr to the section's start_addr */
            nextBlkPtr = heap_ptr->sections[section_number].start_addr;
         }
      }
      else
      {
         nextBlkPtr = (mem_block_header_type *) ((char *) block_ptr + block_ptr->forw_offset);
      }

   }
   else
   {
       nextBlkPtr =  block_ptr->last_flag  ? heap_ptr->first_block
           : (mem_block_header_type *) ((char *) block_ptr + block_ptr->forw_offset);
   }


   /*just to satisfy Klockwork, below if-else condition is added,
   however we are sure that at this point nextBlkPtr can not be NULL*/
   if(nextBlkPtr){
      if(nextBlkPtr->free_flag == kBlockFree){
         pblk = (uint16*)nextBlkPtr;
         MEMHEAP_ASSERT_RETURN(!INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)nextBlkPtr), heap_ptr, (mem_block_header_type*)nextBlkPtr);
      }
      else{
         pblk = (uint16*)nextBlkPtr;
         MEMHEAP_ASSERT_RETURN(!INTEGRITY_CHECK_ON_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)nextBlkPtr), heap_ptr, (mem_block_header_type*)nextBlkPtr);
      }
       return nextBlkPtr;
    }
    else{
      /*It should not reach to else condition*/
      MEMHEAP_ASSERT_RETURN(0, heap_ptr, block_ptr);
      return heap_ptr->first_block;
    }

} /* END mem_get_next_block */

/*===========================================================================
FUNCTION MEM_INIT_HEAP

DESCRIPTION
  Initializes the heap_ptr object and sets up inMemoryChunk for use with the
  heap_ptr object.  inMemoryChunk may be aligned on any boundary.  Beginning
  bytes will be skipped until a paragraph boundary is reached.  Do NOT pass
  in NULL pointers.  infail_fnc_ptr may be NULL in which case no function will
  be called if mem_malloc or mem_calloc is about to fail.  If infail_fnc_ptr
  is provided, it will be called once and then the allocation will be
  attempted again.  See description of my_allocator_failed_proc for details.
  There is no protection for initializing a heap more than once.  If a heap
  is re-initialized, all pointers previously allocated from the heap are
  immediately invalidated and their contents possibly destroyed.  If that's
  the desired behavior, a heap may be initialized more than once.
===========================================================================*/
/*lint -sem(mem_init_heap,1p,2p,2P>=3n) */
void mem_init_heap(
   mem_heap_type                 *heap_ptr,
      /* Statically allocated heap structure
      */
   void                          *heap_mem_ptr,
      /* Pointer to contiguous block of memory used for this heap
      */
   unsigned long                  heap_mem_size,
      /* The size in bytes of the memory pointed to by heap_mem_ptr
      */
   mem_allocator_failed_proc_type fail_fnc_ptr
      /* Function to call when allocation fails, can be NULL
      */
)
{
  char *memory_end_ptr;
    /* 1 beyond computed end of memory passed in to use as heap.
    */
  char *memory_start_ptr;
    /* The computed beginning of the memory passed in to use as heap.  This
       computed value guarantees the heap actually starts on a paragraph
       boundary.
    */
  unsigned long chunks;
    /* How many whole blocks of size kMinChunkSize fit in the area of
       memory starting at memory_start_ptr and ending at (memory_end_ptr-1)
    */

  uint16 * pblk = NULL;
  uint32 magic_num_index_local=0;

  MEMHEAP_ASSERT(heap_ptr, 0, 0);
  /* Since we are accessing magic number index array and couple of other
     globals , lets lock the global mutex */
  MEM_GLOBAL_LOCK();
  MEMHEAP_ASSERT(magic_num_index < MAX_HEAP_INIT, heap_ptr, 0); /* support at the most 30 heaps*/

  if( (heap_ptr->magic_num) &&
      (heap_ptr->magic_num == magic_num[heap_ptr->magic_num_index])){
    /* heap is already initialized so just return */
    MEM_GLOBAL_UNLOCK();
    return;
  }

  memset(heap_ptr, 0, sizeof(mem_heap_type));

  if( heap_mem_size < MIN_HEAP_SIZE_FOR_BINS){
     heap_ptr->legacy_check = kUseLegacyImpl;
  }else{
     heap_ptr->legacy_check = kUseBINsImpl;
  }

  MEMHEAP_ASSERT(heap_mem_ptr, heap_ptr, 0);
  MEMHEAP_ASSERT(heap_mem_size, heap_ptr, heap_mem_ptr);
  MEMHEAP_ASSERT(heap_mem_size >= (2*kMinChunkSize-1), heap_ptr, heap_mem_ptr);

  memory_start_ptr = (char *)heap_mem_ptr;
  memory_end_ptr   = memory_start_ptr + heap_mem_size;
  /* Initialize the memheap critical section */

  if (AR_EOK != posal_mutex_create(&(heap_ptr->memheap_crit_sect), POSAL_HEAP_DEFAULT))
  {
     ERR_FATAL("Failed to create heap mutex");
  }

  /* by default it is critical section */
  heap_ptr->lock_fnc_ptr = mem_heap_enter_crit_sect;
  heap_ptr->free_fnc_ptr = mem_heap_leave_crit_sect;

  /* Advance to the nearest paragraph boundary. This while loop should work
  ** regardless of how many bits are required for address pointers near or
  ** far, etc.
  **
  ** Turn off lint "size incompatibility" warning because cast from pointer
  ** to unsigned long will lose bits, but we don't care because we're only
  ** interested in the least significant bits and we never cast back into a
  ** pointer, so the warning can be safely ignored
  */
  /*lint --e(507)*/
  while( (((uintptr_t)memory_start_ptr) & (kMinChunkSize - 1U)) )
  {
     ++memory_start_ptr;
  }

  chunks = (unsigned long) ((memory_end_ptr - memory_start_ptr) / kMinChunkSize);

  heap_ptr->first_block            = (mem_block_header_type *) memory_start_ptr;
  heap_ptr->next_block             = heap_ptr->first_block;
  heap_ptr->number_of_sections     = 0;

/* Making number of free sections as 1 during init and tid to max value of unsigned int.
   Number of free sections will be decremented by 1 on first malloc call so number of 
   free sections will be 0 once section0 gets used after init.
   We will use this max value of unsigned int as default value when we reset the tid */

  heap_ptr->number_of_free_sections  = 1;
  heap_ptr->mem_alloc_add_section_tid   = UINT_32_MAX_VAL;

  heap_ptr->sections[heap_ptr->number_of_sections].last_block = heap_ptr->first_block;

  posal_mutex_lock(mem_heap_critical_section);
  magic_num_index_local=magic_num_index_array[magic_num_index];
  magic_num_index++;
  posal_mutex_unlock(mem_heap_critical_section);

  mem_heap_get_random_num((&(magic_num[magic_num_index_local])), 4);
  heap_ptr->magic_num = magic_num[magic_num_index_local];
  heap_ptr->magic_num_index = magic_num_index_local;

  heap_ptr_table[magic_num_index_local] = heap_ptr;
  MEM_GLOBAL_UNLOCK();

  mem_heap_get_random_num(&(heap_ptr->magic_num_free), 2);
  mem_heap_get_random_num(&(heap_ptr->magic_num_used), 2);

  mem_init_block_header(heap_ptr->first_block, chunks * kMinChunkSize, heap_ptr);
  heap_ptr->first_block->last_flag = (char) kLastBlock;
  heap_ptr->first_block->start_flag = (char) kStartBlock;
  heap_ptr->total_blocks           = 1;
  heap_ptr->max_used               = 0;
  heap_ptr->max_request            = 0;
  heap_ptr->used_bytes             = 0;
  heap_ptr->total_bytes            = chunks * kMinChunkSize;

  heap_ptr->sections[heap_ptr->number_of_sections].size= chunks * kMinChunkSize;
  heap_ptr->sections[heap_ptr->number_of_sections].start_addr=(void *)memory_start_ptr;

  heap_ptr->fail_fnc_ptr           = fail_fnc_ptr;
  heap_ptr->largest_free_block = heap_ptr->total_bytes;



  if(heap_ptr->legacy_check & kUseBINsImpl){
    init_binToUSeForMalloc(heap_ptr, heap_ptr->first_block);
    memheap_addNodeToBin(heap_ptr, heap_ptr->first_block);
  }

  heap_ptr->first_block->section_index = heap_ptr->number_of_sections;
  heap_ptr->number_of_sections++;

  pblk = (uint16*)(heap_ptr->first_block);
  // ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, pblk);
  ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)(heap_ptr->first_block));

  return;
} /* END mem_init_heap */

/*===========================================================================
FUNCTION MEM_CALLOC

DESCRIPTION
  Allocates enough space for elt_count elements each of elt_size bytes
  from the heap and initializes the space to nul bytes.  If
  heap_ptr is NULL or elt_count or elt_size is 0, the NULL pointer will
  be silently returned.

  Returns a pointer to the newly allocated block, or NULL if the block
  could not be allocated.
===========================================================================*/
/*lint -sem(mem_calloc,1p,2n>=0&&3n>=0&&(@p==0||@P==2n*3n)) */
void* mem_calloc(
  mem_heap_type *heap_ptr,
     /* Heap from which to allocate
     */
  size_t         elt_count,
     /* Number of elements to allocate
     */
  size_t         elt_size
     /* Size of each element
     */
)
{

  register size_t total_length;
    /* the computed total length of the allocation request in bytes
    */
  void *answer;
    /* the block of memory to return to satisfy the request
    */

  if( !(OVERFLOW_CHECK(elt_count, elt_size))){
    //MSG_2(MSG_SSID_DFLT, MSG_LEGACY_HIGH," mem_calloc_debug() Integer overflow elt_count = %d elt_size =%d",elt_count,elt_size); TODO:
    return NULL;
  }

  total_length = elt_count * elt_size;
  MEMHEAP_ASSERT_RETURN( !os_is_in_irq_mode() || mem_heap_callable_by_isr(heap_ptr), heap_ptr, 0); 
  answer = mem_malloc(heap_ptr, total_length);
  if( answer )
  {
    /* calloc always returns cleared memory blocks
    */
    memset(answer, 0, total_length);
  }
  return answer;
} /* END mem_calloc */

/*===========================================================================
FUNCTION MEM_DEINIT_HEAP

DESCRIPTION
  De-Initializes the heap_ptr object only if the heap is in reset state.
  User is responsible for freeing all the allocated pointers before  calling
  into this function.
===========================================================================*/
void mem_deinit_heap(
   mem_heap_type                 *heap_ptr
      /* Statically allocated heap structure
      */
)
{

  /* Assert here if heap_ptr is NULL */
  MEMHEAP_ASSERT(heap_ptr, 0, 0);

  /* Before decreasing the magic_num_index, make sure that the heap is init
     and validate if heap passed is a valid heap  */
  MEMHEAP_ASSERT(((heap_ptr->magic_num) &&
      (heap_ptr->magic_num == magic_num[heap_ptr->magic_num_index])), 0, 0);

  /* If heap is init using mem_heap_init then we would have its entry in
     heap_ptr_table */
  MEMHEAP_ASSERT(heap_ptr_table[heap_ptr->magic_num_index] == heap_ptr, 0, 0);

  /* Get the lock before accessing the globals */
  /* At any point of time. We need only one heap
     to deinit. We don't need to lock the per heap
     mutex since global lock should take care of blocking
     all other threads */
  MEM_GLOBAL_LOCK();

  /* return the magic number */
  magic_num_index--;
  if(magic_num_index < MAX_HEAP_INIT)
  {
    magic_num_index_array[magic_num_index]=heap_ptr->magic_num_index;
    heap_ptr_table[heap_ptr->magic_num_index] = NULL;
  }

  MEM_GLOBAL_UNLOCK();

  // if(heap_ptr!=&amss_mem_heap){
  //   __wrap_free(heap_ptr->heapStatistics);
  // }
 /* De-initialize heap only if all the allocated blocks are freed */
 if(heap_ptr->used_bytes == 0)
 {
   posal_mutex_destroy(&(heap_ptr->memheap_crit_sect));
   memset(&(heap_ptr->memheap_crit_sect),0,sizeof(posal_mutex_t));
   memset(heap_ptr, 0, sizeof(mem_heap_type));
   memset(heap_ptr, 0, sizeof(mem_heap_type));
 }
 else
 {
#if !defined( MEMHEAP_ASSERT_WARN )
   ERR_FATAL("Heap %p Deinit Unsuccessful, used bytes is %llu",
                (void *)heap_ptr, (unsigned long long)heap_ptr->used_bytes);
#else /* MEMHEAP_ASSERT_WARN */
   MEMHEAP_ASSERT(heap_ptr->used_bytes == 0, heap_ptr, 0);
#endif /* MEMHEAP_ASSERT_WARN */
 }
}

/*===========================================================================
FUNCTION MEM_MALLOC

DESCRIPTION
  Allocates a block of size bytes from the heap.  If heap_ptr is NULL
  or size is 0, the NULL pointer will be silently returned.

  Returns a pointer to the newly allocated block, or NULL if the block
  could not be allocated.
===========================================================================*/
/*lint -sem(mem_malloc,1p,2n>=0&&(@p==0||@P==2n)) */
void* mem_malloc(
  mem_heap_type *heap_ptr,
     /* Heap from which to allocate
     */
  size_t         size
     /* Number of bytes to allocate
     */
)
{
  register int attempts = 2;
    /* how many times maximum to try to find a block of the requested
       size.  The second attempt is only made if the first attempt
       fails AND an allocator failed proc is called */

  unsigned long chunks;
    /* the computed minimum size of the memory block in chunks needed
       to satisfy the request */

  unsigned long actualSize;
    /* the computed minimum size of the memory block in bytes needed
       to satisfy the request */

  unsigned char bonusBytes;
    /* the computed number of unused bytes at the end of the allocated
       memory block.  Will always be < kMinChunkSize */

  mem_block_header_type *freeBlock = NULL;
    /* the free block found of size >= actualSize */

  void *answer = NULL;
    /* the address of memory to be returned to the caller */

  uint16 * pblk = NULL;

  uint32 blockHeaderSize=MEMHEAP_HEADER_SIZE;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/


  MEMHEAP_ASSERT_RETURN(heap_ptr != NULL, 0, 0);
  MEMHEAP_ASSERT_RETURN(!os_is_in_irq_mode() || mem_heap_callable_by_isr(heap_ptr), heap_ptr, 0);


  if (!size) return NULL;

  /* chunks overflow check : check max memory that can be malloc'd at a time */
  if( (0xFFFFFFFF - ( kMinChunkSize + MEMHEAP_HEADER_SIZE) )
        < ((unsigned long) size)) return NULL;


  chunks = ((unsigned long) size + blockHeaderSize
            + kMinChunkSize - 1) / kMinChunkSize;
  actualSize = chunks * kMinChunkSize;
  bonusBytes = (unsigned char)
                (actualSize - size - blockHeaderSize);

  do {
    /* This odd contortion of a do while loop exists to
       allow definitions for the BEGIN & END CRITICAL macros to
       introduce a new block nesting level.  Furthermore, we don't
       want a critical section active during the allocator failed
       callback */

    if (attempts == 1) {
      /* If there's a fail proc, call it now OUTSIDE of any
         critical section and then try the allocation again.
         Otherwise, we fail now */

      mem_allocator_failed_proc_type saveProc;

      BEGIN_CRITICAL_SECTION(heap_ptr);
      saveProc = heap_ptr->fail_fnc_ptr;
      /*check high_mem_block_size if its less than actualSize then set it to actualSize
      inorder to avoid releasing the memory if added by failure function
      before this request can be served, since we release mutex before calling failure function*/
     if (heap_ptr->high_mem_block_size < actualSize)
     {
        heap_ptr->high_mem_block_size = actualSize;
     }
      //heap_ptr->fail_fnc_ptr = NULL;
      END_CRITICAL_SECTION(heap_ptr);
      if (saveProc) {
        /* Must call failure procedure -- notice
           that no critical section is active at
           the moment */
        (*saveProc)(heap_ptr, size);

        if(heap_ptr->mem_alloc_add_section_tid == UINT_32_MAX_VAL)
        {
            heap_ptr->mem_alloc_add_section_tid = (uint32_t)mem_heap_get_thread_id();
        }
        else
        {
            while(heap_ptr->mem_alloc_add_section_tid!=UINT_32_MAX_VAL)
            {
                //Wait for tid to become UINT_32_MAX_VAL
            }
        }
        /* Now must restore failure proc */
        //BEGIN_CRITICAL_SECTION(heap_ptr);
        //heap_ptr->fail_fnc_ptr = saveProc;
        //END_CRITICAL_SECTION(heap_ptr);
      }
      else {
        break;  /* don't bother trying to find
                   a free block again because
                   there was no failure proc
                   to call to free up memory */
      }
    }

    BEGIN_CRITICAL_SECTION(heap_ptr);
    if (attempts == 2) {
      //do a integrity check for the first block, if it fails
      // and if there is only one block in the heap, that lpm
      //reset might have happened and regenerate the data

      if((heap_ptr->total_blocks == 1) && (heap_ptr->used_bytes==0) )
      {
            mem_init_block_header(heap_ptr->first_block, heap_ptr->total_bytes, heap_ptr);
            heap_ptr->first_block->last_flag = (char) kLastBlock;
            heap_ptr->first_block->start_flag = (char) kStartBlock;
            pblk = (uint16*)(heap_ptr->first_block);
            // ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, pblk);
            //ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)(heap_ptr->first_block));
      }
    }

    MEMHEAP_ASSERT_RETURN(heap_ptr->magic_num == magic_num[heap_ptr->magic_num_index], heap_ptr, 0);

   if(heap_ptr->legacy_check & kUseBINsImpl){
      freeBlock = findNRemoveFreeBlockInBINs(heap_ptr,NULL, actualSize);
    }
    else{
      freeBlock = mem_find_free_block(heap_ptr, actualSize);
    }

    if (freeBlock)
    {
      /* split the block (if necessary) and return the new block */
      unsigned long forw_offset= freeBlock->forw_offset;
      MEMHEAP_ASSERT_RETURN(forw_offset > 0, heap_ptr, freeBlock);
      // frd offset and actual size are chunk aligned
      if (forw_offset > actualSize)
      {
        /* must split into two free blocks */
        int newBlockSize = forw_offset - actualSize;

        mem_block_header_type *newBlock = (mem_block_header_type *)
                                          ((char *) freeBlock + actualSize);
        mem_init_block_header(newBlock, newBlockSize, heap_ptr);

        newBlock->section_index=freeBlock->section_index;
        newBlock->last_flag = freeBlock->last_flag;
        if(freeBlock->last_flag ==kLastBlock)
          heap_ptr->sections[newBlock->section_index].last_block = newBlock;

        freeBlock->forw_offset = actualSize;
        freeBlock->last_flag = 0;


        ++heap_ptr->total_blocks;

      //Add this new remaining free block after spliting into the free Block list
        if(heap_ptr->legacy_check & kUseBINsImpl){
          memheap_addNodeToBin(heap_ptr, newBlock);

           //Update largest block on the heap
           heap_ptr->largest_free_block= findLargestBlockSize(heap_ptr);
           /*Check if we are running low on memory and if a function is
             registered to allocate more memory from HLOS. */
        }
        //memheap_copy_frd_offset_at_end(newBlock, heap_ptr);
        pblk = (uint16*)newBlock;
        // ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, pblk);
        ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)newBlock);
      }

      if(heap_ptr->legacy_check & kUseBINsImpl)
      {

         //Update largest block on the heap
         heap_ptr->largest_free_block= findLargestBlockSize(heap_ptr);
         /*Check if we are running low on memory and if a function is
           registered to allocate more memory from HLOS. */

           if((NULL != heap_ptr->mem_low_func_ptr) &&
              (heap_ptr->largest_free_block < heap_ptr->low_mem_block_size) &&
              (MEM_STATE_ADD_MEM_REQUESTED != heap_ptr->state_add_sections))
           {
              // Call the registered callback function.
              memheap_warning_low_func_type lowMemProc;
              lowMemProc = heap_ptr->mem_low_func_ptr;
              (void)(*lowMemProc)(heap_ptr);
              heap_ptr->state_add_sections = MEM_STATE_ADD_MEM_REQUESTED;
           }
       }


      /* mark the block as used and return it */
     freeBlock->free_flag=(char)kBlockUsed;
     freeBlock->extra=bonusBytes;

   /* Decrement the number of free sections by 1
      corresponding to the increment we did in mem_free when num_used became 0
      for this section */

     if(heap_ptr->sections[freeBlock->section_index].num_used == 0)
     {
       heap_ptr->number_of_free_sections -= 1;
     }

     heap_ptr->sections[freeBlock->section_index].num_used += actualSize;
      /*  set up next block to search for
          next allocation request */
      if(!(heap_ptr->legacy_check & kUseBINsImpl)){
        //Assuming legacy does not have sections
        heap_ptr->next_block = mem_get_next_block(heap_ptr, freeBlock,0);
       } else{
        /* this is unused member incaseof BINs updating for debug purpose*/
         heap_ptr->next_block =  freeBlock;
       }

      /* Calculate actual user data size (excluding header and padding) */
      size_t actual_user_size = freeBlock->forw_offset - MEMHEAP_HEADER_SIZE - freeBlock->extra;

      size_t new_used_bytes = heap_ptr->used_bytes + actual_user_size;
      if (new_used_bytes <= heap_ptr->total_bytes && new_used_bytes <= 0x100000000ULL) {
        heap_ptr->used_bytes = new_used_bytes;
      }

      MEMHEAP_ASSERT_RETURN(heap_ptr->total_bytes >= heap_ptr->used_bytes, heap_ptr, freeBlock);

      if (heap_ptr->used_bytes > heap_ptr->max_used) {
        heap_ptr->max_used = heap_ptr->used_bytes;
      }
      if (size > heap_ptr->max_request) {
        heap_ptr->max_request = size;
      }

     /*set the frd_Offset_info in the free block to NULL for security */
      {
        frd_Offset_info *temp;
        temp = (frd_Offset_info*)((char*)freeBlock + freeBlock->forw_offset - sizeof(frd_Offset_info));
        temp->freeBlock_frdOff = 0;
        temp->pad = 0;
      }
      pblk = (uint16*)freeBlock;
      // ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, pblk);
      ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)freeBlock);
      answer = (char *) freeBlock + blockHeaderSize;
    }

    if(heap_ptr->mem_alloc_add_section_tid != UINT_32_MAX_VAL)
    {
        if(heap_ptr->mem_alloc_add_section_tid == (uint32_t)mem_heap_get_thread_id())
        {
            heap_ptr->mem_alloc_add_section_tid = UINT_32_MAX_VAL;
        }
    }

    END_CRITICAL_SECTION(heap_ptr);

  } while (--attempts && !answer);


   if (!answer && mem_allocator_failed_hook) {
      (*mem_allocator_failed_hook)(heap_ptr, size);
   }

  return answer;
} /* END mem_malloc */

/*===========================================================================
FUNCTION MEM_FREE

DESCRIPTION
  Deallocates the ptr block of memory.  If ptr is NULL, heap_ptr is NULL or
  ptr is outside the range of memory managed by heap_ptr, then this function
  call does nothing (and is guaranteed to be harmless).  This function will
  ASSERT if it can detect an attempt to free an already freed block.  (This
  is not always reliable though, so it might not catch it.)
===========================================================================*/
/*lint -sem(mem_free,1p) */
void mem_free(
  mem_heap_type *heap_ptr,
  void          *ptr
)
{
  mem_block_header_type *theBlock;
  frd_Offset_info *temp;
  uint32          sizeBlockHeader=MEMHEAP_HEADER_SIZE;
  uint16 * pblk = NULL;
  uint32 forw_offset=0;
  uint16 extra=0;
  memheap_section_free_func_type section_free_func[MEM_HEAP_SECTIONS_MAX];
  void *section_free_start[MEM_HEAP_SECTIONS_MAX];
  unsigned int section_free_size[MEM_HEAP_SECTIONS_MAX];
  unsigned int sections_to_free = 0;
  unsigned int free_index;

  if (heap_ptr == NULL || ptr == NULL) {
    return;
  }

  heap_ptr->incomingBlock = ptr;

  BEGIN_CRITICAL_SECTION(heap_ptr);

  /* Get the block header */
  theBlock = (mem_block_header_type *)((char *) ptr - sizeBlockHeader);

  /* Check for block alignment to 16 - if not aligned, exit gracefully */
  if (((uintptr_t)theBlock % kMinChunkSize) != 0)
  {
     END_CRITICAL_SECTION(heap_ptr);
     return;  /* Not aligned - not from heap manager */
  }

  /* Boundary check for the ptr passed to free */
  MEMHEAP_ASSERT(BOUNDARY_CHECK_SECTIONS(theBlock, heap_ptr), heap_ptr, theBlock);

  /* Check for valid forward offset */
  forw_offset=theBlock->forw_offset;
  MEMHEAP_ASSERT( forw_offset >= sizeof(freeBlockList), heap_ptr, theBlock);

  /* Make sure forw_offset is not spilling over the heap boundary */
  MEMHEAP_ASSERT(FRD_OFFSET_CHECK_SECTIONS(theBlock, heap_ptr), heap_ptr, theBlock);

  /* Try to detect corruption */
  pblk = (uint16*)theBlock;
  MEMHEAP_ASSERT(!INTEGRITY_CHECK_ON_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)theBlock), heap_ptr, (mem_block_header_type*)theBlock);

  /* Make sure extra is reasonable */
  extra=theBlock->extra;
  MEMHEAP_ASSERT( extra < kMinChunkSize, heap_ptr, theBlock);

  /* Try to detect corruption. */
  MEMHEAP_ASSERT(!theBlock->free_flag, heap_ptr, theBlock);  /* Attempt to detect multiple frees of same block */

  if (!theBlock->free_flag) /* Be intelligent about not munging the heap if a multiple free of the same block is detected */
  {
    /* Calculate size to free */
    size_t size_to_free = forw_offset - sizeBlockHeader - extra;

    /* Validate BEFORE updating */
    AR_MSG(DBG_HIGH_PRIO,
           "FREE: ptr=0x%lx, size_to_free=%lu, used_bytes=%lu, total_bytes=%lu",
           (uintptr_t)ptr, size_to_free, heap_ptr->used_bytes, heap_ptr->total_bytes);

    MEMHEAP_ASSERT(size_to_free <= heap_ptr->used_bytes, heap_ptr, theBlock);

    if (size_to_free > heap_ptr->used_bytes) {
       AR_MSG(DBG_ERROR_PRIO,
              "FREE: CORRUPTION! size_to_free=%lu > used_bytes=%lu, resetting to 0",
              size_to_free, heap_ptr->used_bytes);
       heap_ptr->used_bytes = 0;
    } else {
       heap_ptr->used_bytes -= size_to_free;
    }

    /* Validate AFTER updating */
    if (heap_ptr->used_bytes > heap_ptr->total_bytes ||
        heap_ptr->used_bytes > 0x100000000ULL) {
       AR_MSG(DBG_ERROR_PRIO,
              "FREE: CORRUPTION! used_bytes=%lu is invalid (total=%lu), resetting to 0",
              heap_ptr->used_bytes, heap_ptr->total_bytes);
       heap_ptr->used_bytes = 0;
    }

    AR_MSG(DBG_HIGH_PRIO, "FREE: After free, used_bytes=%lu", heap_ptr->used_bytes);

    MEMHEAP_ASSERT(heap_ptr->total_bytes >= heap_ptr->used_bytes, heap_ptr, theBlock);

    heap_ptr->sections[theBlock->section_index].num_used -= forw_offset;

    theBlock->free_flag = (char) kBlockFree;

    /* try to do defragmentation if possible*/
    /*check if it can concatenate the previous block of the theBlock*/
    if(theBlock->start_flag != kStartBlock)
    {
      mem_block_header_type *preFreeBlock;
      int validBlock = FALSE;
      temp = (frd_Offset_info*)((char*)theBlock - sizeof(frd_Offset_info));

      if(!((temp->freeBlock_frdOff)%kMinChunkSize))
      {
        if(MEMHEAP_MIN_BLOCK_SIZE == temp->freeBlock_frdOff)
        {
           validBlock = TRUE;
        }
        else if(temp->pad  == magic_num[heap_ptr->magic_num_index])
        {
          if(FOOTER_FRD_OFFSET_CHECK_SECTIONS(theBlock, heap_ptr, temp->freeBlock_frdOff))
          {
            validBlock = TRUE;
          }
        }

        if(validBlock)
        {
           preFreeBlock =  (mem_block_header_type *)((char*)theBlock - temp->freeBlock_frdOff);
           pblk = (uint16*)preFreeBlock;

           if((char *)preFreeBlock >= (char *)heap_ptr->sections[preFreeBlock->section_index].start_addr)
           {
              if(BOUNDARY_CHECK_SECTIONS(preFreeBlock, heap_ptr)
                 && (preFreeBlock->forw_offset == temp->freeBlock_frdOff)
                 && FRD_OFFSET_CHECK_SECTIONS(preFreeBlock, heap_ptr)
                 &&(!INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)preFreeBlock))
                 &&(preFreeBlock->free_flag  == kBlockFree))
              {
                 if(heap_ptr->legacy_check & kUseBINsImpl){
                   (void)findNRemoveFreeBlockInBINs(heap_ptr, preFreeBlock, 0);
                 }
                 temp->freeBlock_frdOff = 0;
                 temp->pad = 0;
                 --heap_ptr->total_blocks;
                 preFreeBlock->forw_offset=preFreeBlock->forw_offset+forw_offset;
                 preFreeBlock->last_flag = theBlock->last_flag;
                 if(theBlock->last_flag ==kLastBlock)
                    heap_ptr->sections[preFreeBlock->section_index].last_block = preFreeBlock;

                 {
                   uint32 *temp = (uint32*)theBlock;
                   temp[0] = 0;
                   temp[1] = 0;
                 }
                 theBlock = preFreeBlock;
              }
           }
        }
      }
    }

    /*check if it can concatenate the next block of the theBlock*/
    if(theBlock->last_flag != kLastBlock){
      char *end_address=(char*)(heap_ptr->first_block) + heap_ptr->total_bytes;
      if(heap_ptr->number_of_sections > 1)
      {
        uint16 section_number=theBlock->section_index;
        end_address=(char *)((heap_ptr->sections[section_number]).start_addr) +  (heap_ptr->sections[section_number]).size;
      }
      forw_offset=theBlock->forw_offset;
      if(((char*)theBlock + forw_offset) < end_address)
      {
         mem_block_header_type *nextFreeBlock =
           (mem_block_header_type *)((char *)theBlock + forw_offset);
         if(nextFreeBlock->free_flag == kBlockFree)
         {
           pblk = (uint16*)nextFreeBlock;
           MEMHEAP_ASSERT(!INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)nextFreeBlock), heap_ptr, (mem_block_header_type*)nextFreeBlock);
           MEMHEAP_ASSERT(BOUNDARY_CHECK_SECTIONS(nextFreeBlock, heap_ptr), heap_ptr, nextFreeBlock);
           MEMHEAP_ASSERT(FRD_OFFSET_CHECK_SECTIONS(nextFreeBlock,heap_ptr), heap_ptr, nextFreeBlock);
           if(heap_ptr->legacy_check & kUseBINsImpl){
             (void)findNRemoveFreeBlockInBINs(heap_ptr, nextFreeBlock, 0);
           }

           theBlock->forw_offset += nextFreeBlock->forw_offset;
           theBlock->last_flag = nextFreeBlock->last_flag;
           if(nextFreeBlock->last_flag ==kLastBlock)
              heap_ptr->sections[theBlock->section_index].last_block = theBlock;

           {
             uint32 *temp = (uint32*)nextFreeBlock;
             temp[0] = 0;
             temp[1] = 0;
           }
           --heap_ptr->total_blocks;
         }else{
            pblk = (uint16*)nextFreeBlock;
            MEMHEAP_ASSERT(!INTEGRITY_CHECK_ON_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)nextFreeBlock), heap_ptr, (mem_block_header_type*)nextFreeBlock);
         }
      }
    }

    if (theBlock < heap_ptr->next_block) {
      heap_ptr->next_block = theBlock;
    }

    if(heap_ptr->legacy_check & kUseBINsImpl){
      memheap_addNodeToBin(heap_ptr, (void*)theBlock);

      if(heap_ptr->largest_free_block < theBlock->forw_offset)
      {
         heap_ptr->largest_free_block = theBlock->forw_offset;
      }
    }

    pblk = (uint16*)theBlock;
    ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)theBlock);
    memheap_copy_frd_offset_at_end(theBlock, heap_ptr);
  }

   if(heap_ptr->sections[theBlock->section_index].num_used==0)
   {
       heap_ptr->number_of_free_sections += 1;
   }

   if((heap_ptr->number_of_sections > 1)&&
      (NULL != heap_ptr->sect_free_func_ptr)&&
      (heap_ptr->number_of_free_sections >= 1 &&
      heap_ptr->mem_alloc_add_section_tid == UINT_32_MAX_VAL))
   {
      int i;
      unsigned int numSections;
      mem_heap_section section;
      numSections = heap_ptr->number_of_sections;
      i = 1;

      while(numSections > 1 && i < MEM_HEAP_SECTIONS_MAX)
      {
         section = heap_ptr->sections[i];
         if(section.start_addr == NULL)
         {
            i++;
            continue;
         }

         if(section.num_used == 0)
         {
            (void)findNRemoveFreeBlockInBINs(heap_ptr, section.start_addr, 0);
            MEMHEAP_ASSERT(((mem_block_header_type*)section.start_addr)->forw_offset == section.size, section.start_addr, section.size);
            MEMHEAP_ASSERT(sections_to_free < MEM_HEAP_SECTIONS_MAX, heap_ptr, section.start_addr);

            section_free_start[sections_to_free] = heap_ptr->sections[i].unaligned_start;
            section_free_size[sections_to_free] = heap_ptr->sections[i].size;
            section_free_func[sections_to_free] = heap_ptr->sect_free_func_ptr;

            if(heap_ptr->first_block == heap_ptr->sections[i].start_addr)
            {
               int j;
               for(j = 0; j < MEM_HEAP_SECTIONS_MAX; j++)
               {
                  if(j != i && heap_ptr->sections[j].start_addr != NULL)
                  {
                     heap_ptr->first_block = heap_ptr->sections[j].start_addr;
                     break;
                  }
               }
            }

            memset(&heap_ptr->sections[i],0, sizeof(mem_heap_section));
            heap_ptr->total_bytes -= section_free_size[sections_to_free];
            heap_ptr->total_blocks --;
            heap_ptr->number_of_sections --;
            heap_ptr->number_of_free_sections--;
            sections_to_free++;
            heap_ptr->state_add_sections = MEM_STATE_ADD_MEM_DEFAULT;
         }
         numSections -- ;
         i++;
      }
      heap_ptr->largest_free_block = findLargestBlockSize(heap_ptr);
   }

   END_CRITICAL_SECTION(heap_ptr);

   for (free_index = 0; free_index < sections_to_free; free_index++)
   {
      if (section_free_func[free_index])
      {
         (*section_free_func[free_index])(heap_ptr, section_free_start[free_index], section_free_size[free_index]);
      }
   }
}

/*===========================================================================
FUNCTION MEM_MEMALIGN

DESCRIPTION
  This function allocate a memory block from the heap(heap_ptr) of size(size)
  having the alocated memory block address aligned with block_size.
===========================================================================*/
void* mem_memalign(
  mem_heap_type *heap_ptr,
  size_t           block_size, /*need to aligned with*/
  size_t           size /*requested memory size*/
)
{
   size_t block_mask = block_size - 1;
   uint16 * pblk = NULL;
    size_t actualSize=0;
   unsigned long chunks;
   unsigned int allocatedBlockSize=0;
   void *ptr=NULL, *ptr_align=NULL;
   mem_block_header_type *prevBlock=NULL,*trailingBlock=NULL,*newBlock=NULL;
   unsigned int prevBlockSize=0,trailingBlockSize=0;
   unsigned int originalBlockSize=0;

   MEMHEAP_ASSERT_RETURN(heap_ptr != NULL, 0, 0);
   MEMHEAP_ASSERT_RETURN(heap_ptr->magic_num == magic_num[heap_ptr->magic_num_index], heap_ptr, 0);


   // if the size is zero or block size is zero or block size is not a multiple of 2 return null
   if ((size == 0)  || (block_size == 0) || (block_size & block_mask) != 0)
    {
      return NULL;
    }
   // malloc req size should be the the block size + 16 byte alignment size so that later on we have
   // two blocks to free one in front and one in back

   // calculate the chunks from the size
   chunks = ((unsigned long) size + MEMHEAP_HEADER_SIZE + kMinChunkSize - 1) / kMinChunkSize;

   allocatedBlockSize =(chunks * kMinChunkSize);
   //actualSize is 2*block_size + 16 byte aligned size
   // why 2 is because it is possible that the first aligned address is not able to accomdate
   // the block header + we also need to accomodate block header for trailing block
   actualSize =2*block_size + allocatedBlockSize + MEMHEAP_HEADER_SIZE;

   ptr=mem_malloc(heap_ptr,actualSize);

   if (ptr == 0)
   {
      return NULL;
   }

   if (((size_t)ptr & block_mask) == 0)
   {
      BEGIN_CRITICAL_SECTION(heap_ptr);

      newBlock = (mem_block_header_type *)((char *)ptr - MEMHEAP_HEADER_SIZE);
      originalBlockSize = newBlock->forw_offset;
      if (originalBlockSize < allocatedBlockSize)
      {
         END_CRITICAL_SECTION(heap_ptr);
         return ptr;
      }

      trailingBlockSize = originalBlockSize - allocatedBlockSize;
      if ((trailingBlockSize > 0) && (trailingBlockSize < kMinChunkSize))
      {
         allocatedBlockSize += trailingBlockSize;
         trailingBlockSize = 0;
      }

      if(trailingBlockSize >= kMinChunkSize)
      {
         trailingBlock = (mem_block_header_type *)((char *)newBlock + allocatedBlockSize);

         mem_init_block_header(trailingBlock, trailingBlockSize, heap_ptr);
         trailingBlock->last_flag = newBlock->last_flag;
         trailingBlock->section_index = newBlock->section_index;
         if(trailingBlock->last_flag == kLastBlock){
            heap_ptr->sections[trailingBlock->section_index].last_block = trailingBlock;
         }

         newBlock->forw_offset = allocatedBlockSize;
         newBlock->last_flag = 0;
         heap_ptr->total_blocks=heap_ptr->total_blocks+1;
         memheap_copy_frd_offset_at_end(trailingBlock, heap_ptr);
         ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)trailingBlock);
         if(heap_ptr->legacy_check & kUseBINsImpl){
            memheap_addNodeToBin(heap_ptr, trailingBlock);
         }
      }

      newBlock->free_flag=(char) kBlockUsed;
      newBlock->extra = (unsigned char)(allocatedBlockSize - size - MEMHEAP_HEADER_SIZE);
      ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)newBlock);

      heap_ptr->sections[newBlock->section_index].num_used -= (originalBlockSize - allocatedBlockSize);
      if (heap_ptr->used_bytes >= actualSize) {
         heap_ptr->used_bytes = heap_ptr->used_bytes - actualSize + size;
      } else {
         heap_ptr->used_bytes = size;
      }
      if(heap_ptr->legacy_check & kUseBINsImpl){
         heap_ptr->largest_free_block = findLargestBlockSize(heap_ptr);
      }

      END_CRITICAL_SECTION(heap_ptr);
      return ptr;
   }

   BEGIN_CRITICAL_SECTION(heap_ptr);


   // Align the pointer
   ptr_align  = (void *)(((size_t)ptr + block_mask) & ~block_mask);

   // if the aligned pointer can not accomodate the block header look for next aligned header
   if(((char *)ptr_align -(char *)ptr ) < (MEMHEAP_HEADER_SIZE + 1))
      ptr_align  = (void *)(((size_t)ptr_align + 1 + block_mask) & ~block_mask);


   // now the pointer is properly aligned, we need to free the first half and later half and create a header in front of ptr_align
   prevBlock = (mem_block_header_type *)((char *)ptr - MEMHEAP_HEADER_SIZE);

   prevBlockSize = (char *)ptr_align -(char *)ptr ;
   if ((prevBlockSize < kMinChunkSize) || (prevBlockSize % kMinChunkSize) != 0)
   {
      END_CRITICAL_SECTION(heap_ptr);
      mem_free(heap_ptr, ptr);
      return NULL;
   }

   originalBlockSize = prevBlock->forw_offset;
   if (originalBlockSize < (prevBlockSize + allocatedBlockSize))
   {
      END_CRITICAL_SECTION(heap_ptr);
      mem_free(heap_ptr, ptr);
      return NULL;
   }

   trailingBlockSize = prevBlock->forw_offset - prevBlockSize - allocatedBlockSize;
   if ((trailingBlockSize > 0) && (trailingBlockSize < kMinChunkSize))
   {
      allocatedBlockSize += trailingBlockSize;
      trailingBlockSize = 0;
   }
   //old block forward offset is difference between aligned ptr and non aligned one

   prevBlock->forw_offset = prevBlockSize;
   prevBlock->free_flag = (char) kBlockFree;
   prevBlock->extra = 0;

   //creating another block, add to block
   heap_ptr->total_blocks = heap_ptr->total_blocks + 1;

   newBlock = (mem_block_header_type *)((char *)ptr_align - MEMHEAP_HEADER_SIZE);
   mem_init_block_header(newBlock, allocatedBlockSize, heap_ptr);

   newBlock->last_flag = prevBlock->last_flag;
   prevBlock->last_flag = 0;
   newBlock->section_index = prevBlock->section_index;
   if(newBlock->last_flag ==kLastBlock)
      heap_ptr->sections[newBlock->section_index].last_block = newBlock;

   newBlock->free_flag=(char) kBlockUsed;

   newBlock->extra = (unsigned char)
                (allocatedBlockSize - size - MEMHEAP_HEADER_SIZE);
   // add gaurd bytes to the new block
   pblk = (uint16*)newBlock;
  //  ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, pblk);
  ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)newBlock);

   memheap_copy_frd_offset_at_end(prevBlock, heap_ptr);
   ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)prevBlock);
   if(heap_ptr->legacy_check & kUseBINsImpl){
      memheap_addNodeToBin(heap_ptr, prevBlock);
   }

   // boundary for next block
   if(trailingBlockSize >= kMinChunkSize)
   {
      trailingBlock = (mem_block_header_type *)((char *)ptr_align + allocatedBlockSize - MEMHEAP_HEADER_SIZE);

      mem_init_block_header(trailingBlock, trailingBlockSize, heap_ptr);

      trailingBlock->free_flag = (char) kBlockFree;
      trailingBlock->last_flag = newBlock->last_flag;
      trailingBlock->section_index = newBlock->section_index;
      if(trailingBlock->last_flag == kLastBlock){
         heap_ptr->sections[trailingBlock->section_index].last_block = trailingBlock;
      }

      heap_ptr->total_blocks=heap_ptr->total_blocks+1;
      memheap_copy_frd_offset_at_end(trailingBlock, heap_ptr);
      ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)trailingBlock);
      if(heap_ptr->legacy_check & kUseBINsImpl){
         memheap_addNodeToBin(heap_ptr, trailingBlock);
      }

      newBlock->last_flag = 0;
      // update gaurd bytes to the new block
      pblk = (uint16*)newBlock;
      // ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, pblk);
      ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)newBlock);

   }
   heap_ptr->sections[newBlock->section_index].num_used -= (originalBlockSize - allocatedBlockSize);
   if (heap_ptr->used_bytes >= actualSize) {
      heap_ptr->used_bytes = heap_ptr->used_bytes - actualSize + size;
   } else {
      heap_ptr->used_bytes = size;
   }
   if(heap_ptr->legacy_check & kUseBINsImpl){
      heap_ptr->largest_free_block = findLargestBlockSize(heap_ptr);
   }

   END_CRITICAL_SECTION(heap_ptr);

   return ptr_align;
}
/*===========================================================================
FUNCTION MEM_REALLOC

DESCRIPTION
  Resizes the ptr block of memory to be size bytes while preserving the
  block's contents.  If the block is shortened, bytes are discarded off the
  end.  If the block is lengthened, the new bytes added are not initialized
  and will have garbage values.  If heap_ptr is NULL, the contents of ptr are
  unchanged and the function silently returns NULL.  If ptr is NULL, the
  functions behaves exactly like mem_malloc (see above).  If ptr is not NULL
  and size is 0, the function behaves exactly like mem_free (see below).  If
  the block cannot be resized, ptr is not NULL and size is not 0, then NULL
  is returned and the original block is left untouched.  If the ptr block IS
  successfully resized and the returned value is different from the ptr value
  passed in, the old block passed in must be considered deallocated and no
  longer useable (i.e. do NOT try to mem_free it!)  This function will ASSERT
  if it can detect a bad pointer or a pointer to a free block within the
  range of memory managed by heap_ptr.  However, it's not always possible to
  do this.  Passing in a ptr block that is outside the memory managed by
  heap_ptr will result in a silent return of NULL with the contents of ptr
  unchanged.  This function will call mem_malloc if it can't grow the block
  in place, so the allocater failed function WILL be called if the heap is
  out of room to grow the block.

  Returns a pointer to the beginning of the resized block of memory (which
  may be different than ptr) or NULL if the block cannot be resized.
===========================================================================*/
/*lint -sem(mem_realloc,1p,3n>=0&&(@p==0||@P==3n)) */
void *mem_realloc(
  mem_heap_type *heap_ptr,
     /* Heap in which to re-allocate
     */
  void          *ptr,
     /* A block previously allocated from heap_ptr
     */
  size_t         size
     /* New size (in bytes) of the ptr block of memory
     */
)
{
  size_t oldSize;
    /* the logical size of the old block passed in */

  unsigned long chunks;
    /* the minimum number of memory chunks needed to satisfy the request */

  unsigned long actualSize;
    /* the size in bytes of the minimum number of chunks needed to satisfy
       the request */

  unsigned char bonusBytes;
    /* the computed number of unused bytes in a block satisfying the
       new block size request */

  size_t sizeChange;
    /* a signed value representing the increase (positive value) in block
       size or the decrease (negative value) in block size following a
       successful mem_realloc request -- number is in logical bytes */

  mem_block_header_type *theBlock;
    /* The address of the memory block header controlling the memory
       addressed by the ptr argument */

  mem_block_header_type *followingBlock;
    /* A loop variable used when attempting to collapse adjacent following
       free blocks to satisfy a grow request */
  uint16 * pblk = NULL;
  uint32 sizeBlockHeader = MEMHEAP_HEADER_SIZE;
  uint32 forw_offset=0;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

  MEMHEAP_ASSERT_RETURN(heap_ptr != NULL, 0, ptr);
  MEMHEAP_ASSERT_RETURN(!os_is_in_irq_mode() || mem_heap_callable_by_isr(heap_ptr), heap_ptr, ptr);
  MEMHEAP_ASSERT_RETURN(heap_ptr->magic_num == magic_num[heap_ptr->magic_num_index], heap_ptr, ptr);
  heap_ptr->incomingBlock = ptr;

  /* check max memory that can be malloc'd at a time */

  if( (unsigned long) size > (heap_ptr->total_bytes - heap_ptr->used_bytes -
                             MEMHEAP_HEADER_SIZE) ) return NULL;

  /*
   * This is one nasty evil function to implement -- it has
   * to know everything about the heap and tweak it in wierd
   * ways to grow a block.  Ugh.
   */

  if (!ptr)
  {
    return mem_malloc(heap_ptr, size);
  }
  if (!size)
  {
    mem_free(heap_ptr, ptr);
    return NULL;
  }

  MEMHEAP_ASSERT_RETURN(heap_ptr->first_block, heap_ptr, ptr);
  theBlock = (mem_block_header_type *)
                    ((char *) ptr - sizeBlockHeader);

  pblk = (uint16*)theBlock;
  MEMHEAP_ASSERT_RETURN(!(INTEGRITY_CHECK_ON_USED_HEADER(heap_ptr->magic_num_used,(mem_block_header_type*)theBlock)), heap_ptr,  (mem_block_header_type*)theBlock);
  MEMHEAP_ASSERT_RETURN(BOUNDARY_CHECK_SECTIONS(theBlock, heap_ptr), heap_ptr, theBlock);


  /* Attempt to detect a free block passed in */
  MEMHEAP_ASSERT_RETURN(!(theBlock->free_flag), heap_ptr, theBlock);
  forw_offset=theBlock->forw_offset;


  if (theBlock->free_flag) return NULL; /* Behave sensibly then */

  oldSize = (size_t) mem_get_block_logical_size(theBlock, heap_ptr);
  if (oldSize == size) return ptr; /* No size change, return same pointer */

  sizeChange = size - oldSize;
  chunks = ((unsigned long) size + sizeBlockHeader
                                    + kMinChunkSize - 1) / kMinChunkSize;
  actualSize = chunks * kMinChunkSize;
  bonusBytes = (unsigned char)
                      (actualSize - size - sizeBlockHeader);

  if (forw_offset < actualSize) {
    /* We must grow the block.  This can take one
       of two forms:
         1) Grow the block in place if there are
            enough adjacent free block(s).
         2) Malloc a new block, copy the preserved
            bytes into it and free the old block.
       Option (1) is kinda tricky and that code
       is done here.  Option (2) is handled by just
       calling malloc, memcpy, & free */

    void *answer = NULL;
    mem_block_header_type *newBlock, *nextFollowingBlock;
    unsigned long sizeNeeded = actualSize - forw_offset;

    /* Begin by attempting (1) */
    BEGIN_CRITICAL_SECTION(heap_ptr);

    /* This code looks a lot like mem_find_free_block, but it's not
       exactly the same */

    followingBlock = mem_get_next_block(heap_ptr, theBlock,0);

     if (followingBlock > theBlock && followingBlock->free_flag)
    {
      // remove this followingBlock from the free list as it will be used here
      if(heap_ptr->legacy_check & kUseBINsImpl){
        (void)findNRemoveFreeBlockInBINs(heap_ptr, followingBlock, 0);
      }
      uint32 following_block_forw_offset=followingBlock->forw_offset;
      if (following_block_forw_offset >= sizeNeeded)
         {
        unsigned char fixupNext;
        //following block is big split it
        if (following_block_forw_offset > sizeNeeded)
        {
          /* must split free block into two free blocks */

          nextFollowingBlock = mem_get_next_block(heap_ptr, followingBlock,1);
          newBlock = (mem_block_header_type *)
                                  ((char *) followingBlock + sizeNeeded);

          mem_init_block_header(newBlock,
                                  following_block_forw_offset - sizeNeeded, heap_ptr);
          newBlock->last_flag = followingBlock->last_flag;
            newBlock->section_index = followingBlock->section_index;

           if(followingBlock->last_flag ==kLastBlock)
              heap_ptr->sections[newBlock->section_index].last_block = newBlock;
          followingBlock->forw_offset = sizeNeeded;
          followingBlock->last_flag = 0;
          pblk = (uint16*)followingBlock;
          // ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, pblk);
          //ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)followingBlock);
          ++heap_ptr->total_blocks;

          if (heap_ptr->next_block == nextFollowingBlock) {
            /* Backup our next fit searching pointer */
            heap_ptr->next_block = newBlock;
          }
          // add this newBlock into the free list
          if(heap_ptr->legacy_check & kUseBINsImpl){

           if(heap_ptr->largest_free_block < newBlock->forw_offset)
           {
              heap_ptr->largest_free_block = newBlock->forw_offset;
           }

            memheap_addNodeToBin(heap_ptr, (void*)newBlock);
          }
          memheap_copy_frd_offset_at_end(newBlock, heap_ptr);
          pblk = (uint16*)newBlock;
          // ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, pblk);
          ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)newBlock);

          //Update the largest block in the heap
          heap_ptr->largest_free_block = findLargestBlockSize(heap_ptr);
        }
        /* Now join the correct size free block onto the end of theBlock */
        theBlock->last_flag = followingBlock->last_flag;
      if(followingBlock->last_flag ==kLastBlock)
         heap_ptr->sections[theBlock->section_index].last_block = theBlock;

         heap_ptr->sections[theBlock->section_index].num_used -= theBlock->forw_offset;


        theBlock->forw_offset += followingBlock->forw_offset;
        /* now set the followingBlock's header info. to NULL */
        {
          uint32 *temp = (uint32*)followingBlock; /*did it like this for optimization purpose*/
          temp[0] = 0;
          temp[1] = 0;
        }
        --heap_ptr->total_blocks;
        heap_ptr->used_bytes = heap_ptr->used_bytes + sizeChange;

        MEMHEAP_ASSERT_RETURN(heap_ptr->total_bytes >= heap_ptr->used_bytes, heap_ptr, ptr);

        theBlock->extra = bonusBytes;
        heap_ptr->sections[theBlock->section_index].num_used += theBlock->forw_offset;

        fixupNext = (heap_ptr->next_block == followingBlock);
        pblk = (uint16*)theBlock;
        // ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, pblk);
        ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)theBlock);

        if (heap_ptr->used_bytes > heap_ptr->max_used) {
          heap_ptr->max_used = heap_ptr->used_bytes;
        }
        if (size > heap_ptr->max_request) {
          heap_ptr->max_request = size;
        }
        followingBlock = mem_get_next_block(heap_ptr, theBlock,1);

        if (fixupNext) heap_ptr->next_block = followingBlock;
        MEMHEAP_ASSERT_RETURN(theBlock->forw_offset == actualSize, heap_ptr, theBlock);
        answer = ptr; /* Trigger return when out of critical section */
      }//if size is greater or equal
      else
      {
       // we need to add the followingBlock back into the free list as it is not used
        if(heap_ptr->legacy_check & kUseBINsImpl){
          memheap_addNodeToBin(heap_ptr, (void*)followingBlock);
        }
        memheap_copy_frd_offset_at_end(followingBlock, heap_ptr);
        pblk = (uint16*)followingBlock;
        ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free,(mem_block_header_type*)followingBlock);
      }
    }


    if (answer)
    {
      END_CRITICAL_SECTION(heap_ptr);
      return ptr; /* (1) succeeded, return now */
    }
    END_CRITICAL_SECTION(heap_ptr);
    /* Must use method (2) */
    answer = mem_malloc(heap_ptr, size);

    if (!answer) return NULL; /* No room return NULL, orig. ptr unchanged */
    memcpy(answer, ptr, oldSize);
    mem_free(heap_ptr, ptr);
    return answer; /* Return new block */
  }

  BEGIN_CRITICAL_SECTION(heap_ptr);

  if (theBlock->forw_offset > actualSize)
  {
    /* We must shrink the block down in size which
       means splitting it into two and marking the
       new block as free */
    mem_block_header_type *newBlock;
    heap_ptr->sections[theBlock->section_index].num_used -= theBlock->forw_offset;
    followingBlock = mem_get_next_block(heap_ptr, theBlock,1);
    newBlock = (mem_block_header_type *) ((char *) theBlock + actualSize);
    mem_init_block_header(newBlock, theBlock->forw_offset - actualSize, heap_ptr);
    newBlock->last_flag = theBlock->last_flag;
    newBlock->section_index=theBlock->section_index;
    if(theBlock->last_flag ==kLastBlock)
       heap_ptr->sections[newBlock->section_index].last_block = newBlock;

    theBlock->forw_offset = actualSize;
    theBlock->last_flag = 0;
    pblk = (uint16*)theBlock;
    // ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, pblk);
    ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)theBlock);

    ++heap_ptr->total_blocks;
    if(heap_ptr->legacy_check & kUseBINsImpl){
      memheap_addNodeToBin(heap_ptr, newBlock);
      memheap_copy_frd_offset_at_end(newBlock, heap_ptr);
      heap_ptr->largest_free_block = findLargestBlockSize(heap_ptr);
    }
    else{
      memheap_copy_frd_offset_at_end(newBlock, heap_ptr);
    }
    ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)newBlock);
    heap_ptr->sections[theBlock->section_index].num_used += theBlock->forw_offset;
  }

  heap_ptr->used_bytes = heap_ptr->used_bytes + sizeChange;

  MEMHEAP_ASSERT_RETURN(heap_ptr->total_bytes >= heap_ptr->used_bytes, heap_ptr, ptr);
  theBlock->extra = bonusBytes;
  pblk = (uint16*)theBlock;
  // ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, pblk);
  ADD_GUARD_BYTES_TO_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)theBlock);
  if (heap_ptr->used_bytes > heap_ptr->max_used) {
    heap_ptr->max_used = heap_ptr->used_bytes;
  }
  if (size > heap_ptr->max_request) {
    heap_ptr->max_request = size;
  }

  END_CRITICAL_SECTION(heap_ptr);

  return ptr;
} /* END mem_realloc */

void mem_init_block_header(
   mem_block_header_type *block_ptr,
     /* Memory header block to be initialized
     */
   unsigned long          size,
     /* The size of the block of memory controlled by this
        memory header block INCLUDING the size of the
        header block itself
     */
     mem_heap_type *heap_ptr
)
{
  char *p_temp;
  MEMHEAP_ASSERT(block_ptr, heap_ptr, 0);
  MEMHEAP_ASSERT(size >= sizeof(freeBlockList), heap_ptr, block_ptr);

  p_temp = ((char*)block_ptr);
  memset(p_temp, 0 , sizeof(freeBlockList));
  block_ptr->free_flag   = (char) kBlockFree;
  block_ptr->forw_offset = size;

  ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free, block_ptr);

  /* Set the footer with proper magic and forward offset */
  {
     frd_Offset_info *block_footer;
     block_footer = (frd_Offset_info*)(p_temp + size - sizeof(frd_Offset_info));

     /* Set the forward offset in footer */
     block_footer->freeBlock_frdOff = size;

     /* Set the magic number in footer (only if block is larger than minimum) */
     if(size != kMinChunkSize){
       block_footer->pad = magic_num[heap_ptr->magic_num_index];
     } else {
       block_footer->pad = 0;
     }
  }

  return;
} /* END mem_init_block_header */

/*===========================================================================
FUNCTION memheap_copy_frd_offset_at_end

DESCRIPTION
      This function will copy the forward offset of the memory block at the end
      of the block(which will be used later while doing defragmentation)
===========================================================================*/

void memheap_copy_frd_offset_at_end(mem_block_header_type *mem_block, mem_heap_type *heap_ptr)
{
  frd_Offset_info *temp = NULL;
  // store the frd_offset at the last bytes in the free block
  temp = (frd_Offset_info *)((char*)mem_block + (mem_block->forw_offset - sizeof(frd_Offset_info)));
  if(mem_block->forw_offset != kMinChunkSize){
    temp->pad = magic_num[heap_ptr->magic_num_index];
  }
  temp->freeBlock_frdOff = mem_block->forw_offset;
}

/*===========================================================================
FUNCTION FINDLARGESTBLOCKSIZE

DESCRIPTION
  Helper function to find the largest block size in the heap.
  This is achieved by starting at the last bin and working backwards to find the
  first bin that contains the largest block on the heap.

  Returns size of the largest block on the heap.

===========================================================================*/
unsigned int findLargestBlockSize(mem_heap_type *heap_ptr )
{
   binStruct *binToSearch;
   int i = MEMHEAP2_BIN_COUNT - 1;

   // Going backwards find the first bin that contains a node.
   while(!(heap_ptr->BIN[i]).lastNode && i > 0)
     i--;

   //As per heap design, the  last block is the largest block in a bin.
   binToSearch = &heap_ptr->BIN[i];

   if(binToSearch->lastNode){
      return binToSearch->lastNode->freeBlock.forw_offset;
   }
   else{
      return 0;
   }
}

/*===========================================================================
FUNCTION MEM_FIND_FREE_BLOCK

DESCRIPTION
  Find a free block of at least inSizeNeeded total bytes.  Collapse
  adjacent free blocks along the way.

  Returns a pointer to a memory block header describing a free block
  of at least inSizeNeeded total bytes.  Returns NULL if no such free
  block exists or can be created by collapsing adjacent free blocks.
===========================================================================*/
mem_block_header_type *mem_find_free_block(
   mem_heap_type *heap_ptr,
     /*  The heap to search for a free block
     */
   unsigned long  size_needed
     /*  The minimum size in bytes of the block needed (this size
         INCLUDES the size of the memory block header itself)
     */
)
{
  long searchBlocks;
    /* The maximum number of blocks to search.  After searching this
       many, we've been through the heap once and the allocation fails
       if we couldn't find/create a satisfactory free block */

  mem_block_header_type *followingBlock;
    /* a loop variable used to walk through the blocks of the heap */
  uint16 *pblk = NULL;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

  MEMHEAP_ASSERT_RETURN(heap_ptr, 0, 0);
  MEMHEAP_ASSERT_RETURN(heap_ptr->first_block, heap_ptr, 0);
  /* sanity check for the  heap_ptr->next_block  */
  if((heap_ptr->next_block)->free_flag == kBlockFree){
      pblk = (uint16*)(heap_ptr->next_block);
      MEMHEAP_ASSERT_RETURN(!INTEGRITY_CHECK_ON_FREE_HEADER(heap_ptr->magic_num_free, (mem_block_header_type*)(heap_ptr->next_block)), heap_ptr, (mem_block_header_type*)(heap_ptr->next_block));
   }
   else{
      pblk = (uint16*)(heap_ptr->next_block);
      MEMHEAP_ASSERT_RETURN(!INTEGRITY_CHECK_ON_USED_HEADER(heap_ptr->magic_num_used, (mem_block_header_type*)(heap_ptr->next_block)), heap_ptr, (mem_block_header_type*)(heap_ptr->next_block));
   }

  searchBlocks = (long) heap_ptr->total_blocks;

  followingBlock = mem_get_next_block(heap_ptr, heap_ptr->next_block,0);

  for (; searchBlocks > 0; --searchBlocks, heap_ptr->next_block=followingBlock,
                  followingBlock=mem_get_next_block(heap_ptr, heap_ptr->next_block,0))
  {
    MEMHEAP_ASSERT_RETURN(heap_ptr->next_block->forw_offset > 0, heap_ptr, heap_ptr->next_block);
    MEMHEAP_ASSERT_RETURN(followingBlock->forw_offset > 0, heap_ptr, followingBlock);

    if (heap_ptr->next_block->free_flag)
    {
      if (heap_ptr->next_block->forw_offset >= size_needed)
      {
        return heap_ptr->next_block;
      }
    }
  }
  return 0;       /* didn't find anything */
} /* END mem_find_free_block */

/*===========================================================================
FUNCTION MEM_GET_BLOCK_LOGICAL_SIZE

DESCRIPTION
  Returns the logical block size of a memory block in the heap

  Returns the size (in bytes) of the block excluding block header overhead and
  unused bytes at the end of the block.
===========================================================================*/
/*lint -sem(mem_get_block_logical_size,1p) */
unsigned long mem_get_block_logical_size(
   const mem_block_header_type *block_hdr_ptr,
     /*  A memory block to get the logical size of
     */
    mem_heap_type *heap_ptr
)
{
  uint32 sizeBlockHeader=MEMHEAP_HEADER_SIZE;
  MEMHEAP_ASSERT_RETURN(block_hdr_ptr, heap_ptr, 0);
  MEMHEAP_ASSERT_RETURN(block_hdr_ptr->forw_offset != 0, heap_ptr, block_hdr_ptr);
  MEMHEAP_ASSERT_RETURN(!((block_hdr_ptr->forw_offset)%kMinChunkSize), heap_ptr, block_hdr_ptr);
  return block_hdr_ptr->forw_offset - sizeBlockHeader
            - (block_hdr_ptr->free_flag ? 0 : block_hdr_ptr->extra);
} /* mem_get_block_logical_size */

/*===========================================================================
FUNCTION MEM_HEAP_REMOVE_SECTION

DESCRIPTION
  Function to remove a section from the heap

  Returns None

===========================================================================*/
void mem_heap_remove_section(
   mem_heap_type                 *heap_ptr,
   unsigned int section_index)
   {
   memheap_section_free_func_type freeMemProc;
   void *section_start;
   unsigned int section_size;

   //Sanity checks
   MEMHEAP_ASSERT(heap_ptr, 0, 0);
   MEMHEAP_ASSERT(heap_ptr->sections[section_index].start_addr, heap_ptr, 0);
   MEMHEAP_ASSERT(heap_ptr->sections[section_index].num_used == 0, heap_ptr, heap_ptr->sections[section_index].start_addr);

   BEGIN_CRITICAL_SECTION(heap_ptr);

   //When releasing the section, send the unaligned start address.
   section_start = heap_ptr->sections[section_index].unaligned_start;
   section_size = heap_ptr->sections[section_index].size;
   freeMemProc = heap_ptr->sect_free_func_ptr;

   if(heap_ptr->first_block == heap_ptr->sections[section_index].start_addr)
   {
       int i;
       /*we need to update the first_block since this section is being released*/
       for(i = 0; i < MEM_HEAP_SECTIONS_MAX; i++)
       {
         if(i != section_index && heap_ptr->sections[i].start_addr != NULL)
         {
            heap_ptr->first_block = heap_ptr->sections[i].start_addr;
            break;
         }
       }
   }
   // Clear the section entry in the the heap structure.
   memset(&heap_ptr->sections[section_index],0, sizeof(mem_heap_section));
   // Update all statistics
   heap_ptr->total_bytes -= section_size;
   heap_ptr->total_blocks --;
   heap_ptr->number_of_sections --;
   heap_ptr->number_of_free_sections--;

   END_CRITICAL_SECTION(heap_ptr);

   //Notify client to return the memory to the memory pool or HLOS.
   if (freeMemProc)
      {
     (*freeMemProc)(heap_ptr,section_start, section_size);
   }

   return;
}

/*===========================================================================
FUNCTION MEM_HEAP_USED

DESCRIPTION
  Returns the number of allocated bytes, excluding overhead.
===========================================================================*/
size_t mem_heap_used (mem_heap_type *heap_ptr)
{
  size_t used = 0;

  if (heap_ptr != NULL)
  {
    used = heap_ptr->used_bytes;
  }

  return used;
}

/*===========================================================================
FUNCTION MEM_HEAP_OVERHEAD

DESCRIPTION
  Returns the number of bytes of overhead, per allocation, for the heap.
===========================================================================*/
size_t mem_heap_overhead (mem_heap_type *heap_ptr)
{
#ifdef FEATURE_QUBE
  NOTUSED(heap_ptr);
#endif
  return MEMHEAP_HEADER_SIZE;
}

/*===========================================================================
FUNCTION MEM_HEAP_CONSUMED

DESCRIPTION
  Returns the number of bytes consumed by allocation and overhead.
===========================================================================*/
size_t mem_heap_consumed (mem_heap_type *heap_ptr)
{
  size_t consumed_cnt = 0;

  if (heap_ptr)
  {
    consumed_cnt = heap_ptr->used_bytes;

    consumed_cnt += heap_ptr->total_blocks * MEMHEAP_HEADER_SIZE;
  }

  return consumed_cnt;
}

/*===========================================================================
FUNCTION MEM_HEAP_GET_TOTALS

DESCRIPTION
  Returns heap totals for the heap.  This function IS thread safe.
  Heap must already have been initialized.
  Return totals for the heap.
===========================================================================*/
void mem_heap_get_totals(
   mem_heap_type  *heap_ptr,
      /* The heap to return totals for
      */
   mem_heap_totals_type *totals
      /* A pointer to a totals structure to receive the various
         heap information
      */
)
{
  mem_heap_block_iterator_type heapIter;
    /* heap iterator used to collect heap statistics */

  mem_block_header_type theBlock;
    /* holds info returned by heap iterator */

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

  MEMHEAP_ASSERT(heap_ptr, 0, totals);
  MEMHEAP_ASSERT(totals, heap_ptr, 0);

  BEGIN_CRITICAL_SECTION(heap_ptr);
  memset(totals, 0, sizeof(*totals));
  mem_heap_block_iterator_init(&heapIter, heap_ptr);
  totals->max_logical_used = heap_ptr->max_used;
  totals->max_logical_request = heap_ptr->max_request;
  while (mem_heap_block_iterator_next(&heapIter, &theBlock, 1))
  {
    unsigned long blkSize = mem_get_block_logical_size(&theBlock, heap_ptr);
    ++totals->current_block_count;
    totals->header_bytes += MEMHEAP_HEADER_SIZE;
    if (theBlock.free_flag)
    {
      totals->free_bytes += blkSize;
      if (blkSize > totals->largest_free_block)
        totals->largest_free_block = blkSize;
    }
    else
    {
      ++totals->used_blocks;
      totals->used_bytes += blkSize;
      totals->wasted_bytes += theBlock.extra;
    }
  }
  totals->total_physical_bytes = totals->free_bytes
                                    + totals->used_bytes
                                    + totals->wasted_bytes
                                    + totals->header_bytes;
  MEMHEAP_ASSERT(totals->used_bytes == heap_ptr->used_bytes, heap_ptr, totals);
  MEMHEAP_ASSERT(totals->current_block_count >= 1, heap_ptr, totals);
  MEMHEAP_ASSERT(totals->current_block_count <= heap_ptr->total_blocks, heap_ptr, totals);
  MEMHEAP_ASSERT(totals->total_physical_bytes == heap_ptr->total_bytes, heap_ptr, totals);
  END_CRITICAL_SECTION(heap_ptr);
} /* mem_heap_get_totals */

/*===========================================================================
FUNCTION mem_heap_add_section

DESCRIPTION
  Add a section to an existing heap.
  The section added is either merged with the existing heap if the heap is contigous and a new section
  is not create, Or the section is added as an additional section in the heap.
===========================================================================*/

void mem_heap_add_section(
   /* Statically allocated heap structure   */
   mem_heap_type                 *heap_ptr,
   /* Pointer to contiguous block of memory used for this section  */
   void                          *section_start,
   /* Size of the section  */
   unsigned long                  section_size)
{
   char *memory_end_ptr;
   char *memory_start_ptr;
   mem_block_header_type *newBlock;
   unsigned long chunks;
   uint16 * pblk = NULL;
   int i;
   uint16 sect_index =0 ;

   MEMHEAP_ASSERT(heap_ptr, section_start, 0);
   MEMHEAP_ASSERT(heap_ptr->number_of_sections < MEM_HEAP_SECTIONS_MAX, heap_ptr, section_start);
   MEMHEAP_ASSERT(heap_ptr->legacy_check, heap_ptr, 0);
   /* Do not allow section to be added to a heap that is using legacy heap manager implementation */

   memory_start_ptr = (char *)section_start;
   memory_end_ptr   = memory_start_ptr + section_size;

   BEGIN_CRITICAL_SECTION(heap_ptr);

   {
      /* The added section cannot be merged with an existing one, just add an additional section in the heap */
      /* Advance to the nearest paragraph boundary */
      /*lint --e(507)*/
      while( (((uintptr_t)memory_start_ptr) & (kMinChunkSize - 1U)) )
      {
         ++memory_start_ptr;
      }


      //find the next available section
      for(i = 1; i< MEM_HEAP_SECTIONS_MAX ; i++)
      {
         if(heap_ptr->sections[i].start_addr == NULL)
         {
            sect_index = i;
            break;
         }
      }
      MEMHEAP_ASSERT(sect_index, heap_ptr, section_start);

      /* number_of_sections will contain total number of sections and is also the index in the sections array
            of the heap_ptr where the next section will be added.
          */
      chunks = (unsigned long) ((memory_end_ptr - memory_start_ptr) / kMinChunkSize);

      MEMHEAP_ASSERT((chunks*kMinChunkSize) >= (2*kMinChunkSize-1), heap_ptr, section_start);

      heap_ptr->sections[sect_index].size= chunks * kMinChunkSize;
      heap_ptr->sections[sect_index].start_addr=(void *)memory_start_ptr;
      heap_ptr->sections[sect_index].unaligned_start = section_start;
      heap_ptr->total_blocks++;
      heap_ptr->total_bytes = heap_ptr->total_bytes + (chunks * kMinChunkSize);

         mem_init_block_header((mem_block_header_type *) memory_start_ptr, chunks * kMinChunkSize, heap_ptr);
         newBlock = (mem_block_header_type *)memory_start_ptr;
         newBlock->last_flag = kLastBlock;
      newBlock->start_flag = kStartBlock;
      newBlock->section_index= sect_index;
      heap_ptr->sections[sect_index].last_block = (mem_block_header_type *) memory_start_ptr;
         memheap_addNodeToBin(heap_ptr, (mem_block_header_type *) memory_start_ptr);

         pblk = (uint16*)(memory_start_ptr);
         ADD_GUARD_BYTES_TO_FREE_HEADER(heap_ptr->magic_num_free,(mem_block_header_type*)(memory_start_ptr));
      /* Done adding a section, increment the count of sections and count of free sections*/
      heap_ptr->number_of_sections++;
      heap_ptr->number_of_free_sections++;
      }

   //Update largest block size on heap in case it has changed.
   heap_ptr->largest_free_block= findLargestBlockSize(heap_ptr);
   heap_ptr->state_add_sections = MEM_STATE_ADD_MEM_DEFAULT;

   END_CRITICAL_SECTION(heap_ptr);
   return;
   }

   /*===========================================================================
FUNCTION MEM_HEAP_BLOCK_ITERATOR_NEXT

DESCRIPTION
  Return a memory block header for the next block (or next virtual block)
  in the heap being iterated.  Description is only valid if the function
  returns a non-zero value.

  The heap being iterated should not be changed during the iteration as the
  iterator may get lost or return bogus values.  There is no protection
  against this however.

  Returns:
      zero      There are no more heap blocks to return
      non-zero  The next heap block was returned in outBlock successfully
===========================================================================*/
int mem_heap_block_iterator_next(
   mem_heap_block_iterator_type *block_iter_ptr,
     /* Iterator to return next iterated block from
     */
   mem_block_header_type        *out_block_ptr,
     /* Pointer to a location where a copy of a memory block header
        is placed describing the returned memory block.  Only
        valid if the function returns a non-zero value.
     */
   int                           fake_free_coalesced
     /* Input flag.  zero => return the next block header from the heap
        exactly as it is.  non-zero => return the next virtual block
        header from the heap.  Virtual block headers are created by
        collapsing all adjacent free blocks into one.
     */
)
{
  int ans;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

  MEMHEAP_ASSERT_RETURN(block_iter_ptr, 0, 0);
  MEMHEAP_ASSERT_RETURN(out_block_ptr, block_iter_ptr->mAllocator, block_iter_ptr->mBlock);

  ans = 0;
  if (!block_iter_ptr->mBlock)
  {
    block_iter_ptr->mBlock = block_iter_ptr->mAllocator->first_block;
    block_iter_ptr->section_index = 0;
    if (block_iter_ptr->mBlock) {
      ans = 1;
    }
  }
  else if (!block_iter_ptr->mBlock->last_flag)
  {
    block_iter_ptr->mBlock = mem_get_next_block(block_iter_ptr->mAllocator, block_iter_ptr->mBlock,1);
    ans = 1;

  }else
  {
     block_iter_ptr->section_index = block_iter_ptr->section_index + 1;
     if ( block_iter_ptr->section_index < block_iter_ptr->mAllocator->number_of_sections)
     {
        block_iter_ptr->mBlock = mem_get_next_block(block_iter_ptr->mAllocator, block_iter_ptr->mBlock,1);
        ans = 1;
     }
  }
  memset(out_block_ptr, 0, sizeof(mem_block_header_type));
  if (ans)
  {
    *out_block_ptr = *block_iter_ptr->mBlock;
    if (fake_free_coalesced && out_block_ptr->free_flag)
    {
      /* Pretend as though adjacent free blocks were coalesced */
      for (;;)
      {
        mem_block_header_type *next_block;
        if (block_iter_ptr->mBlock->last_flag) break;
        next_block = mem_get_next_block(block_iter_ptr->mAllocator, block_iter_ptr->mBlock,0);
        if (!next_block->free_flag) break;
        block_iter_ptr->mBlock = next_block;
        out_block_ptr->forw_offset += block_iter_ptr->mBlock->forw_offset;
      }
    }
  }
  return ans;
} /* mem_heap_block_iterator_next */

/*===========================================================================
FUNCTION MEM_HEAP_BLOCK_ITERATOR_INIT

DESCRIPTION
  Initializes an iterator structure to be used for walking the blocks
  in the specified heap.
===========================================================================*/
void mem_heap_block_iterator_init(
   mem_heap_block_iterator_type *block_iter_ptr,
     /*  The Iterator structure to be initialized
     */
   const mem_heap_type          *heap_ptr
     /*  The heap this iterator should iterate over
     */
)
{
  MEMHEAP_ASSERT(block_iter_ptr, heap_ptr, 0);
  MEMHEAP_ASSERT(heap_ptr, 0, block_iter_ptr);

  block_iter_ptr->mAllocator = heap_ptr;
  mem_heap_block_iterator_reset(block_iter_ptr);
} /* mem_heap_block_iterator_init */

/*===========================================================================
FUNCTION MEM_HEAP_BLOCK_ITERATOR_RESET

DESCRIPTION
  Reset a heap block iterator to begin the iteration of heap blocks from
  the beginning.
===========================================================================*/
void mem_heap_block_iterator_reset(
   mem_heap_block_iterator_type *block_iter_ptr
     /* The iterator structure to be reset
     */
)
{
  MEMHEAP_ASSERT(block_iter_ptr, 0, 0);
  block_iter_ptr->mBlock = NULL;
  block_iter_ptr->section_index = 0;
} /* mem_heap_block_iterator_reset */