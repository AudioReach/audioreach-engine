/**
 * \file posal_memory.c
 * \brief
 *    This file contains a utility for memory allocation.
 *
 * \copyright
 *  Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 *  SPDX-License-Identifier: BSD-3-Clause
 */
/* ----------------------------------------------------------------------------
 * Include Files
 * ------------------------------------------------------------------------- */
#include "posal.h"
#include "posal_internal.h"
#include "posal_globalstate.h"
#include "posal_mem_prof.h"
#include "posal_memory_i.h"
#include "posal_memory_heap.h"
/* ----------------------------------------------------------------------------
 * Global Declarations/Definitions
 * ------------------------------------------------------------------------- */
#define TRACK_MEM_STATS_TRUE TRUE
/* Heap Manager Configuration */
#define MAX_CUSTOM_HEAPS 8
/* ----------------------------------------------------------------------------
 * Static Heap Storage
 * ------------------------------------------------------------------------- */
static mem_heap_type apps_default_heap;
static bool_t apps_heap_initialized = FALSE;
/* Custom heap table for additional heaps */
typedef struct {
   mem_heap_type *heap_ptr;
   POSAL_HEAP_ID heap_id;
   bool_t in_use;
} custom_heap_entry_t;
static custom_heap_entry_t custom_heaps[MAX_CUSTOM_HEAPS];
static posal_mutex_t custom_heaps_mutex;
static bool_t custom_heaps_mutex_initialized = FALSE;
/* ----------------------------------------------------------------------------
 * Helper Functions
 * ------------------------------------------------------------------------- */
/**
 * Initialize the custom heaps mutex
 */
static void init_custom_heaps_mutex(void)
{
   /* custom_heaps[] is zero-initialised at file scope; only the mutex needs
    * one-time creation.  The flag check here relies on single-threaded init
    * ordering (normal POSAL startup).  The redundant memset is removed since
    * static storage is already zeroed by the C runtime. */
   if (!custom_heaps_mutex_initialized)
   {
      posal_mutex_create(&custom_heaps_mutex, POSAL_HEAP_DEFAULT);
      custom_heaps_mutex_initialized = TRUE;
   }
}
/**
 * Get custom heap pointer from heap ID. custom_heaps_mutex must be held by caller.
 */
static mem_heap_type* get_heap_from_id(POSAL_HEAP_ID heap_id)
{
   /* Check custom heaps.
    * Island heap IDs are stored with the island bit set (e.g. 0x9, 0xA ...).
    * Use GET_HEAP_ID_WITH_ISLAND_INFO so the comparison includes the island
    * bit and correctly matches entries created by posal_memory_heapmgr_create_v2. */
   uint32_t lookup_id = (uint32_t)GET_HEAP_ID_WITH_ISLAND_INFO(heap_id);
   for (int i = 0; i < MAX_CUSTOM_HEAPS; i++)
   {
      if (custom_heaps[i].in_use && (uint32_t)custom_heaps[i].heap_id == lookup_id)
      {
         return custom_heaps[i].heap_ptr;
      }
   }
   return NULL;
}
/**
 * Check if heap manager should be used for this heap ID
 */
static bool_t should_use_heap_manager(POSAL_HEAP_ID heap_id)
{
   /* Use GET_HEAP_ID_WITH_ISLAND_INFO so island heap IDs (which have the
    * island bit set in addition to the slot index) are also covered. */
   uint32_t lookup_id = (uint32_t)GET_HEAP_ID_WITH_ISLAND_INFO(heap_id);
   /* Use the custom heap manager only for explicitly registered heaps
    * (slot indices 1..POSAL_HEAP_MGR_HEAP_INDEX_END, with or without the
    * island bit).  The default heap (index 0) is served by the system
    * malloc/free path; routing it through the heap manager would require
    * apps_heap_initialized to be TRUE, which is never set in this file. */
   if ((lookup_id & HEAP_ID_MASK) >= POSAL_HEAP_MGR_HEAP_INDEX_START &&
       (lookup_id & HEAP_ID_MASK) <= POSAL_HEAP_MGR_HEAP_INDEX_END)
   {
      return TRUE;
   }
   return FALSE;
}
/*----------------------------------------------------------------------------------------------------------------------
 Heap Manager Allocation Functions
----------------------------------------------------------------------------------------------------------------------*/
void *posal_memory_heapmgr_malloc(uint32_t size, POSAL_HEAP_ID origheapId)
{
   void *ptr = NULL;
   mem_heap_type *heap_ptr = NULL;
   AR_MSG(DBG_HIGH_PRIO, "posal_memory_heapmgr_malloc: size=%u, origheapId=0x%x", size, origheapId);
   init_custom_heaps_mutex();
   posal_mutex_lock(custom_heaps_mutex);
   /* Get and use the heap while holding custom_heaps_mutex so destroy cannot
    * deinitialize/free the heap during the allocation. */
   heap_ptr = get_heap_from_id(origheapId);
   if (!heap_ptr)
   {
      posal_mutex_unlock(custom_heaps_mutex);
      AR_MSG(DBG_ERROR_PRIO, "Failed to get heap for ID 0x%x", origheapId);
      return NULL;
   }
   /* Allocate from heap manager */
   ptr = mem_malloc(heap_ptr, size);
   posal_mutex_unlock(custom_heaps_mutex);
   return ptr;
}
void posal_memory_heapmgr_free(void *ptr, POSAL_HEAP_ID origheapId)
{
   mem_heap_type *heap_ptr = NULL;
   if (!ptr)
   {
      return;
   }
   init_custom_heaps_mutex();
   posal_mutex_lock(custom_heaps_mutex);
   /* Get and use the heap while holding custom_heaps_mutex so destroy cannot
    * deinitialize/free the heap during the free operation. */
   heap_ptr = get_heap_from_id(origheapId);
   if (!heap_ptr)
   {
      posal_mutex_unlock(custom_heaps_mutex);
      AR_MSG(DBG_ERROR_PRIO, "Failed to get heap for ID 0x%x, cannot free", origheapId);
      return;
   }
   /* Free using heap manager */
   mem_free(heap_ptr, ptr);
   posal_mutex_unlock(custom_heaps_mutex);
}
/*----------------------------------------------------------------------------------------------------------------------
 Heap Manager Create/Destroy Functions
----------------------------------------------------------------------------------------------------------------------*/
ar_result_t posal_memory_heapmgr_create(POSAL_HEAP_ID *heap_id_ptr,
                                        void *         heap_start_ptr,
                                        uint32_t       heap_size,
                                        bool_t         is_init_heap_needed)
{
   return AR_EOK;
}
ar_result_t posal_memory_heapmgr_create_v2(POSAL_HEAP_ID *heap_id_ptr,
                                        void *heap_start_ptr,
                                        uint32_t heap_size,
                                        bool_t is_init_heap_needed,
                                        uint32_t heap_type,
                                        posal_heap_tcm_handle_t *tcm_handle_ptr,
                                        char *tcm_name,
                                        uint32_t tcm_name_len)
{
   int i;
   mem_heap_type *new_heap = NULL;
   if (!heap_id_ptr || !heap_start_ptr || heap_size == 0)
   {
      AR_MSG(DBG_ERROR_PRIO, "Invalid parameters for heap creation");
      return AR_EBADPARAM;
   }
   init_custom_heaps_mutex();
   posal_mutex_lock(custom_heaps_mutex);
   /* Find a free slot in custom heaps table */
   for (i = 0; i < MAX_CUSTOM_HEAPS && (POSAL_HEAP_MGR_HEAP_INDEX_START + i) <= POSAL_HEAP_MGR_HEAP_INDEX_END; i++)
   {
      if (!custom_heaps[i].in_use)
      {
         /* Allocate heap structure from standard malloc to avoid recursion */
         new_heap = (mem_heap_type *)malloc(sizeof(mem_heap_type));
         if (!new_heap)
         {
            posal_mutex_unlock(custom_heaps_mutex);
            AR_MSG(DBG_ERROR_PRIO, "Failed to allocate heap structure");
            return AR_ENOMEMORY;
         }
         /* Always initialize before registering. A heap returned with AR_EOK
          * must have valid allocator state for later mem_malloc/mem_free calls. */
         (void)is_init_heap_needed;
         mem_init_heap(new_heap, heap_start_ptr, heap_size, NULL);
         /* Assign heap ID from the slot index.  Island heaps additionally get
          * the island bit set.  Never OR in the caller's uninitialized input. */
         *heap_id_ptr = (POSAL_HEAP_ID)(POSAL_HEAP_MGR_HEAP_INDEX_START + i);
         if (heap_type == POSAL_HEAP_ISLAND)
         {
            *heap_id_ptr = (POSAL_HEAP_ID)((uint32_t)*heap_id_ptr | (uint32_t)POSAL_HEAP_ID_ISLAND_BIT_MASK);
         }
         /* Store in custom heaps table */
         custom_heaps[i].heap_ptr = new_heap;
         custom_heaps[i].heap_id = *heap_id_ptr;
         custom_heaps[i].in_use = TRUE;
         posal_mutex_unlock(custom_heaps_mutex);
         AR_MSG(DBG_HIGH_PRIO, "Custom heap created successfully: heap_id=0x%x, start=%p, size=%u",
                *heap_id_ptr, heap_start_ptr, heap_size);
         return AR_EOK;
      }
   }
   posal_mutex_unlock(custom_heaps_mutex);
   AR_MSG(DBG_ERROR_PRIO, "No free slots for custom heap");
   return AR_ENORESOURCE;
}
ar_result_t posal_memory_heapmgr_destroy(POSAL_HEAP_ID origheapId)
{
   int i;
   uint32_t actual_heap_id = GET_ACTUAL_HEAP_ID(origheapId);
   /* Cannot destroy default heap */
   if (actual_heap_id == POSAL_HEAP_DEFAULT || actual_heap_id == POSAL_DEFAULT_HEAP_INDEX)
   {
      AR_MSG(DBG_ERROR_PRIO, "Cannot destroy default heap");
      return AR_EBADPARAM;
   }
   /* Include the island bit in the lookup so island heap entries are found. */
   uint32_t lookup_id = (uint32_t)GET_HEAP_ID_WITH_ISLAND_INFO(origheapId);
   init_custom_heaps_mutex();
   posal_mutex_lock(custom_heaps_mutex);
   /* Find and destroy the custom heap */
   for (i = 0; i < MAX_CUSTOM_HEAPS; i++)
   {
      if (custom_heaps[i].in_use && (uint32_t)custom_heaps[i].heap_id == lookup_id)
      {
         mem_heap_type *heap_ptr = custom_heaps[i].heap_ptr;
         /* Deinitialize the heap */
         mem_deinit_heap(heap_ptr);
         /* Free the heap structure */
         free(heap_ptr);
         /* Clear the entry */
         custom_heaps[i].heap_ptr = NULL;
         custom_heaps[i].heap_id = 0;
         custom_heaps[i].in_use = FALSE;
         posal_mutex_unlock(custom_heaps_mutex);
         AR_MSG(DBG_HIGH_PRIO, "Heap destroyed successfully: heap_id=0x%x", origheapId);
         return AR_EOK;
      }
   }
   posal_mutex_unlock(custom_heaps_mutex);
   AR_MSG(DBG_ERROR_PRIO, "Heap not found: heap_id=0x%x", origheapId);
   return AR_ENOTEXIST;
}
/*----------------------------------------------------------------------------------------------------------------------
----------------------------------------------------------------------------------------------------------------------*/
bool_t posal_check_if_addr_within_heap_idx_range(uint32_t heap_table_idx, void *target_addr)
{
   if (!target_addr)
   {
      return FALSE;
   }
   /* Check the default heap (index 0) */
   if (heap_table_idx == POSAL_DEFAULT_HEAP_INDEX)
   {
      if (!apps_heap_initialized || !apps_default_heap.first_block)
      {
         return FALSE;
      }
      void *heap_start = (void *)apps_default_heap.first_block;
      void *heap_end   = (char *)heap_start + apps_default_heap.total_bytes;
      return (target_addr >= heap_start && target_addr < heap_end) ? TRUE : FALSE;
   }
   /* Check custom heaps: heap_table_idx is the slot index (0-based within
    * the custom_heaps[] array), not the POSAL_HEAP_ID value. */
   if (heap_table_idx < MAX_CUSTOM_HEAPS)
   {
      if (!custom_heaps_mutex_initialized)
      {
         return FALSE;
      }
      posal_mutex_lock(custom_heaps_mutex);
      bool_t result = FALSE;
      if (custom_heaps[heap_table_idx].in_use && custom_heaps[heap_table_idx].heap_ptr)
      {
         mem_heap_type *heap = custom_heaps[heap_table_idx].heap_ptr;
         if (heap->first_block)
         {
            void *heap_start = (void *)heap->first_block;
            void *heap_end   = (char *)heap_start + heap->total_bytes;
            result = (target_addr >= heap_start && target_addr < heap_end) ? TRUE : FALSE;
         }
      }
      posal_mutex_unlock(custom_heaps_mutex);
      return result;
   }
   return FALSE;
}
/*----------------------------------------------------------------------------------------------------------------------
 test framework has a reference to posal_memory_malloc_internal such that track_mem_stats can be passed as False
for test fwk. For all other purposes posal_memory_aligned_malloc should be directly used
the inline function helps heap tracker to look for original caller. Looks like heap walker looks at 2 levels deep in the
stack only
----------------------------------------------------------------------------------------------------------------------*/
static inline void *posal_memory_malloc_inline(uint32_t unBytes, POSAL_HEAP_ID origheapId, bool_t track_mem_stats)
{
   void *        ptr            = NULL;
   POSAL_HEAP_ID heapId         = GET_ACTUAL_HEAP_ID(origheapId);
   uint32_t      appended_bytes = unBytes;
   /*  check for zero size memory requests.*/
   if (0 == unBytes)
   {
      AR_MSG(DBG_ERROR_PRIO, "Thread 0x%x trying to allocate zero size memory!", posal_thread_get_curr_tid());
      return NULL;
   }
   /* check for requested simulated malloc failure (for robustness testing)
    * Decrement counter only if
    *   a) It is not steady state (Value = -1) (i.e. non-test mode) AND
    *   b) Malloc Fail Count is non zero, i.e. Mem failure has not yet been simulated  */
   if ((0 != posal_globalstate.nSimulatedMallocFailCount) && (-1 != posal_globalstate.nSimulatedMallocFailCount))
   {
      if (0 == --(posal_globalstate.nSimulatedMallocFailCount))
      {
         AR_MSG(DBG_ERROR_PRIO, "Simulated out of memory failure!!");
         return NULL;
      }
   }
   posal_mem_prof_pre_process_malloc(origheapId, &heapId, &appended_bytes);
#ifdef DEBUG_POSAL_MEMORY
   int32_t malloc_count = posal_globalstate.nSimulatedMallocFailCount;
   AR_MSG(DBG_HIGH_PRIO,
          "POSAL: Before Malloc origheapId=0x%X unBytes=%u heapId=0x%X appended_bytes=%u count=%d",
          (unsigned int)origheapId,
          (unsigned int)unBytes,
          (unsigned int)heapId,
          (unsigned int)appended_bytes,
          (int)malloc_count);
#endif /* DEBUG_POSAL_MEMORY*/
   /* check if the heap-id is valid heap-id */
   if (heapId >= POSAL_HEAP_OUT_OF_RANGE)
   {
      AR_MSG(DBG_ERROR_PRIO, "HeapID provided is not valid!!");
      goto __posal_memory_malloc_end;
   }
   /* Check if we should use heap manager */
   if (should_use_heap_manager(origheapId))
   {
      ptr = posal_memory_heapmgr_malloc(appended_bytes, origheapId);
      goto __posal_memory_malloc_end;
   }
   /* Fall back to standard malloc */
   ptr = malloc(appended_bytes);
__posal_memory_malloc_end:
   posal_mem_prof_post_process_malloc(ptr, origheapId, (appended_bytes != unBytes));
   if (NULL == ptr)
   {
      AR_MSG(DBG_ERROR_PRIO,
             "POSAL: Malloc failed - Bytes=%u appended=%u threadID=0x%x origheapId=0x%X heapID=0x%X",
             (unsigned int)unBytes,
             (unsigned int)appended_bytes,
             (unsigned int)posal_thread_get_curr_tid(),
             (unsigned int)origheapId,
             (unsigned int)heapId);
   }
   else
   {
      if (track_mem_stats)
      {
         posal_memory_stats_update(ptr, IS_MALLOC, appended_bytes, origheapId);
      }
   }
#ifdef DEBUG_POSAL_MEMORY
   AR_MSG(DBG_HIGH_PRIO,
          "POSAL: After Malloc ptr=%p origheapId=0x%X unBytes=%u heapId=0x%X appended_bytes=%u",
          ptr,
          (unsigned int)origheapId,
          (unsigned int)unBytes,
          (unsigned int)heapId,
          (unsigned int)appended_bytes);
#endif /* DEBUG_POSAL_MEMORY*/
   return ptr;
}
void *posal_memory_malloc_internal(uint32_t unBytes, POSAL_HEAP_ID origheapId, bool_t track_mem_stats)
{
   return posal_memory_malloc_inline(unBytes, origheapId, track_mem_stats);
}
/*----------------------------------------------------------------------------------------------------------------------
----------------------------------------------------------------------------------------------------------------------*/
void posal_memory_free_internal(void *ptr, bool_t track_mem_stats)
{
   /* check for NULL.*/
   if (!ptr)
   {
      return;
   }
   posal_mem_prof_process_free(ptr);
   /* Check custom heaps before checking default heap */
   if (custom_heaps_mutex_initialized)
   {
      posal_mutex_lock(custom_heaps_mutex);
      for (int i = 0; i < MAX_CUSTOM_HEAPS; i++)
      {
         if (custom_heaps[i].in_use && custom_heaps[i].heap_ptr)
         {
            mem_heap_type *heap = custom_heaps[i].heap_ptr;
            /* Check if pointer is within this heap's range */
            if (heap->first_block)
            {
               void *heap_start = (void*)heap->first_block;
               void *heap_end = (char*)heap_start + heap->total_bytes;
               if (ptr >= heap_start && ptr < heap_end)
               {
                  if (track_mem_stats)
                  {
                     posal_memory_stats_update(ptr, IS_FREE, 0, custom_heaps[i].heap_id);
                  }
                  mem_free(heap, ptr);
                  posal_mutex_unlock(custom_heaps_mutex);
                  return;
               }
            }
         }
      }
      posal_mutex_unlock(custom_heaps_mutex);
   }
   /* Try to determine which heap this pointer belongs to */
   /* Check default heap as fallback */
   if (apps_heap_initialized)
   {
      /* Check if pointer is within default heap range - use first_block, not static array */
      void *heap_start = (void*)apps_default_heap.first_block;
      void *heap_end = (char*)heap_start + apps_default_heap.total_bytes;
      if (ptr >= heap_start && ptr < heap_end)
      {
         if (track_mem_stats)
         {
            posal_memory_stats_update(ptr, IS_FREE, 0, POSAL_DEFAULT_HEAP_INDEX);
         }
         mem_free(&apps_default_heap, ptr);
         return;
      }
   }
   /* Fall back to standard free if not found in any heap manager heap */
   if (track_mem_stats)
   {
      posal_memory_stats_update(ptr, IS_FREE, 0, POSAL_DEFAULT_HEAP_INDEX);
   }
   free(ptr);
}
/*----------------------------------------------------------------------------------------------------------------------
see comment in the other inline function
----------------------------------------------------------------------------------------------------------------------*/
static inline void *posal_memory_aligned_malloc_inline(uint32_t      unBytes,
                                                       uint32_t      unAlignSize,
                                                       POSAL_HEAP_ID origheapId,
                                                       bool_t        track_mem_stats)
{
   POSAL_HEAP_ID heapId = GET_ACTUAL_HEAP_ID(origheapId);
   if (heapId >= POSAL_HEAP_OUT_OF_RANGE)
      return NULL;
   /* only allow alignment to 4 or more bytes.*/
   if (unAlignSize < 4)
   {
      unAlignSize = 4;
   }
   /* alignment must be a power of two */
   if (unAlignSize & (unAlignSize - 1))
   {
      return NULL;
   }
   /* keep out the crazy stuff.*/
   if (unAlignSize > (1 << 30))
   {
      return NULL;
   }
   /* Fall back to manual alignment with standard malloc */
   char *    ptr, *ptr2, *aligned_ptr;
   uintptr_t align_mask = ~((uintptr_t)unAlignSize - 1);
   /* allocate enough for requested bytes + alignment wasteage + 1 word for storing offset*/
   /* (which will be just before the aligned ptr) */
   if (unBytes > UINT32_MAX - unAlignSize - sizeof(int))
   {
      return NULL;
   }
   ptr = (char *)posal_memory_malloc_inline(unBytes + unAlignSize + sizeof(int), origheapId, track_mem_stats);
   if (ptr == NULL)
      return (NULL);
   /* allocate enough for requested bytes + alignment wasteage + 1 word for storing offset */
   ptr2        = ptr + sizeof(int);
   aligned_ptr = (char *)(((uintptr_t)(ptr2 - 1) & align_mask) + (uintptr_t)unAlignSize);
   /* save offset to raw pointer from aligned pointer */
   ptr2           = aligned_ptr - sizeof(int);
   *((int *)ptr2) = (int)(aligned_ptr - ptr);
   return (aligned_ptr);
}
void *posal_memory_aligned_malloc_internal(uint32_t      unBytes,
                                           uint32_t      unAlignSize,
                                           POSAL_HEAP_ID origheapId,
                                           bool_t        track_mem_stats)
{
   return posal_memory_aligned_malloc_inline(unBytes, unAlignSize, origheapId, track_mem_stats);
}
/*----------------------------------------------------------------------------------------------------------------------
----------------------------------------------------------------------------------------------------------------------*/
void posal_memory_aligned_free_internal(void *ptr, bool_t track_mem_stats)
{
   // Check for NULL first before using the ptr to calculate offsets
   if (NULL == ptr)
   {
      return;
   }
   /* The stored offset (in bytes) sits in the int-sized word immediately
    * before the aligned pointer.  Use char* arithmetic to recover the
    * original base pointer without any division or rounding dependency. */
   int *offset_ptr = (int *)ptr - 1;
   char *base_ptr  = (char *)ptr - *offset_ptr;
   /* Free the memory */
   posal_memory_free_internal(base_ptr, track_mem_stats);
}
void *posal_memory_malloc(uint32_t unBytes, POSAL_HEAP_ID origheapId)
{
   return posal_memory_malloc_inline(unBytes, origheapId, TRACK_MEM_STATS_TRUE);
}
void posal_memory_free(void *ptr)
{
   posal_memory_free_internal(ptr, TRACK_MEM_STATS_TRUE);
}
void *posal_memory_aligned_malloc(uint32_t unBytes, uint32_t unAlignSize, POSAL_HEAP_ID origheapId)
{
   return posal_memory_aligned_malloc_inline(unBytes, unAlignSize, origheapId, TRACK_MEM_STATS_TRUE);
}
void posal_memory_aligned_free(void *ptr)
{
   posal_memory_aligned_free_internal(ptr, TRACK_MEM_STATS_TRUE);
}
void posal_memory_aligned_free_v2(void *ptr, POSAL_HEAP_ID heapId)
{
   return posal_memory_aligned_free(ptr);
}
