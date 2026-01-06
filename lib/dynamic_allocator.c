/*
 * dynamic_allocator.c
 *
 *  Created on: Sep 21, 2023
 *      Author: HP
 */
#include <inc/assert.h>
#include <inc/string.h>
#include "../inc/dynamic_allocator.h"

// Global variable definitions
uint32 dynAllocStart = 0;
uint32 dynAllocEnd = 0;

//==================================================================================//
//============================== GIVEN FUNCTIONS ===================================//
//==================================================================================//
//==================================
// [1] GET PAGE VA:
//==================================
__inline__ uint32 to_page_va(struct PageInfoElement *ptrPageInfo)
{
	// Get start VA of the page from the corresponding Page Info pointer
	int idxInPageInfoArr = (ptrPageInfo - pageBlockInfoArr);
	return dynAllocStart + (idxInPageInfoArr << PGSHIFT);
}

//==================================================================================//
//============================ REQUIRED FUNCTIONS ==================================//
//==================================================================================//

//==================================
// [1] INITIALIZE DYNAMIC ALLOCATOR:
//==================================
bool is_initialized = 0;
void initialize_dynamic_allocator(uint32 daStart, uint32 daEnd)
{
	//==================================================================================
	// DON'T CHANGE THESE LINES==========================================================
	//==================================================================================
	{
		assert(daEnd <= daStart + DYN_ALLOC_MAX_SIZE);
		is_initialized = 1;
	}
	//==================================================================================
	//==================================================================================
	// TODO: [PROJECT'25.GM#1] DYNAMIC ALLOCATOR - #1 initialize_dynamic_allocator
	// Your code is here
	//  struct PageInfoElement * arrPtr ;
	//  arrPtr=&pageBlockInfoArr;
	dynAllocStart = daStart;
	dynAllocEnd = daEnd;
	int size52 = (daEnd - daStart) / PAGE_SIZE;
	//   pageBlockInfoArr = daStart;
	for (int e = 0; e < size52; e++)
	{
		pageBlockInfoArr[e].block_size = 0;
		pageBlockInfoArr[e].num_of_free_blocks = 0;
		if (e == size52 - 1)
		{
			pageBlockInfoArr[e].prev_next_info.le_next = NULL;
		}
		else
		{
			pageBlockInfoArr[e].prev_next_info.le_next = &pageBlockInfoArr[e + 1];
		}
		if (e == 0)
		{
			pageBlockInfoArr[e].prev_next_info.le_prev = NULL;
		}
		else
		{
			pageBlockInfoArr[e].prev_next_info.le_prev = &pageBlockInfoArr[e - 1];
		}
		// arrPtr++;
	}
	/*


	*****************
	*                            *         *                 *           *        *
	*                          *  *       *  *              *  *         *  *     *
	***************           *    *     *     *           *    *        *    *   *
	*                       *       *   *       *         ********       *     *  *
	*                      *         * *         *      *        *      *      * *
	*****************     *                       *    *          *     *       *

	*/

	for (int e = 0; e < size52; e++)
	{
		if (pageBlockInfoArr[e].block_size == 0)
		{
			LIST_INSERT_TAIL(&freePagesList, &pageBlockInfoArr[e]);
		}
	}
	int sizeL = LOG2_MAX_SIZE - LOG2_MIN_SIZE + 1; // size of eatch list ****""EMAN""**
	for (int e = 0; e < sizeL; e++)
	{
		LIST_INIT(&freeBlockLists[e]);
	}

	// int size59 = LOG2_MAX_SIZE - LOG2_MIN_SIZE + 1;
	// for(int e =0;e< size59;e++){
	// }
	// Comment the following line
	// panic("initialize_dynamic_allocator() Not implemented yet");
}
//===========================
// [2] GET BLOCK SIZE:
//===========================
inline uint32 get_block_size(void *va)
{
	uint32 EzahA = (uint32)va - dynAllocStart;
	int pgindx = EzahA / PAGE_SIZE;
	struct PageInfoElement *freePage;
	LIST_FOREACH(freePage, &freePagesList)
	{
		if (freePage == &pageBlockInfoArr[pgindx])
			panic("The Page Has no blocks yet");
	}

	return pageBlockInfoArr[pgindx].block_size;
}
//===========================
// 3) ALLOCATE BLOCK:
//===========================
void *alloc_block(uint32 size)
{
	//==================================================================================
	// DON'T CHANGE THESE LINES==========================================================
	//==================================================================================
	{
		assert(size <= DYN_ALLOC_MAX_BLOCK_SIZE);
	}
	//==================================================================================
	//==================================================================================
	// TODO: [PROJECT'25.GM#1] DYNAMIC ALLOCATOR - #3 alloc_block
	// Your code is here
	// Comment the following line
	// panic("alloc_block() Not implemented yet");

	// find nearest power of 2
	int result = 8;
	int i = 0;
	while ((size > result))
	{
		result *= 2;
		++i;
	}
	// find nearest power of 2

	// allocation
	int sizelistcount = LIST_SIZE(&freeBlockLists[i]);
	int freepagescount = LIST_SIZE(&freePagesList);
	bool freepagesempty = (freepagescount == 0);
	bool blockNotAvailable = (sizelistcount == 0);

	if (blockNotAvailable == 0)
	{

		// case 1
		struct BlockElement *chosenBlock = LIST_FIRST(&freeBlockLists[i]);
		uint32 chosenVA = (uint32)chosenBlock;
		int idxCoresspondingPageInfo = ((chosenVA - dynAllocStart) >> PGSHIFT); // get the index of the page info element pointing to the va to be allocated
		pageBlockInfoArr[idxCoresspondingPageInfo].num_of_free_blocks--;
		LIST_REMOVE(&freeBlockLists[i], chosenBlock);
		return (void *)chosenVA;
	}
	else if (LIST_SIZE(&freePagesList) != 0)
	{

		// case 2
		struct PageInfoElement *freePage = LIST_FIRST(&freePagesList);
		freePage->block_size = result;
		freePage->num_of_free_blocks = PAGE_SIZE / result;
		uint32 currentVA = to_page_va(freePage);
		int getaddress = get_page((void *)currentVA);
		int addToVA = 0;
		int numofadds = 0;
		LIST_REMOVE(&freePagesList, freePage);
		while (numofadds != freePage->num_of_free_blocks)
		{
			uint32 blockVA = currentVA + addToVA;
			struct BlockElement *currentBlock;
			currentBlock = (struct BlockElement *)blockVA;
			LIST_INSERT_TAIL(&freeBlockLists[i], currentBlock);
			addToVA += result;
			++numofadds;
		}
		--freePage->num_of_free_blocks;
		struct BlockElement *firstBlock = LIST_FIRST(&freeBlockLists[i]);
		LIST_REMOVE(&freeBlockLists[i], firstBlock);
		return (void *)currentVA;
	}
	else
	{
		bool higherBlockAvailable = 0;
		int j = i + 1;
		if ((blockNotAvailable == 1) && (freepagesempty == 1))
		{
			for (j; j < LOG2_MAX_SIZE - LOG2_MIN_SIZE + 1; ++j)
			{
				if (LIST_SIZE(&freeBlockLists[j]) != 0)
				{
					higherBlockAvailable = 1;
					break;
				}
			}
		}
		if (higherBlockAvailable == 1)
		{
			// case 3
			struct BlockElement *chosenBlock = LIST_FIRST(&freeBlockLists[j]);
			uint32 chosenVA = (uint32)chosenBlock;
			int idxCoresspondingPageInfo = ((chosenVA - dynAllocStart) >> PGSHIFT); // get the index of the page info element pointing to the va to be allocated
			pageBlockInfoArr[idxCoresspondingPageInfo].num_of_free_blocks--;
			LIST_REMOVE(&freeBlockLists[j], chosenBlock);
			return (void *)chosenVA;
		}
		else
		{
			// case 4
			panic("case 4 in dynamic allocator not implemented yet");
		}
	}

	return NULL;
}

//===========================
// [4] FREE BLOCK:
//===========================
void free_block(void *va)
{
	//==================================================================================
	// DON'T CHANGE THESE LINES==========================================================
	//==================================================================================
	{
		assert((uint32)va >= dynAllocStart && (uint32)va < dynAllocEnd);
	}
	//==================================================================================
	//==================================================================================

	// TODO: [PROJECT'25.GM#1] DYNAMIC ALLOCATOR - #4 free_block
	uint16 blockCorrespondingSize = get_block_size(va); // the size of the block to be freed using to map to the right free list
	int freeBlockListsIdx = -3;
	int tempSize = blockCorrespondingSize;
	while (tempSize > 1)
	{
		tempSize /= 2;
		freeBlockListsIdx++;
	}
	struct BlockElement_List *correspondingSizeFreeList = &freeBlockLists[freeBlockListsIdx]; // get the free list corresponding to the block size to be freed
	struct BlockElement *BlocktobeFreed = (struct BlockElement *)va;
	LIST_INSERT_TAIL(correspondingSizeFreeList, BlocktobeFreed);
	int idexCoresspondingPageInfo = (((uint32)va - dynAllocStart) >> PGSHIFT); // get the index of the page info element pointing to the va to be freed
	struct PageInfoElement *page_in_pageInfoArr = &pageBlockInfoArr[idexCoresspondingPageInfo];
	page_in_pageInfoArr->num_of_free_blocks++; // increment the number of free blocks in the page info structure

	uint16 max_num_of_blocks = ((uint16)PAGE_SIZE) / blockCorrespondingSize;

	if (page_in_pageInfoArr->num_of_free_blocks == max_num_of_blocks)
	{
		struct BlockElement *firstBlockPtr = LIST_FIRST(correspondingSizeFreeList);
		uint32 correspondingPageVA = to_page_va(page_in_pageInfoArr);
		LIST_FOREACH(firstBlockPtr, correspondingSizeFreeList)
		{
			if ((uint32)firstBlockPtr >= correspondingPageVA && (uint32)firstBlockPtr < (correspondingPageVA + (uint32)PAGE_SIZE))
			{
				LIST_REMOVE(correspondingSizeFreeList, firstBlockPtr);
			}
			firstBlockPtr = LIST_NEXT(firstBlockPtr);
		}
		page_in_pageInfoArr->num_of_free_blocks = 0;
		page_in_pageInfoArr->block_size = 0;
		return_page((void *)correspondingPageVA);
		LIST_INSERT_TAIL(&freePagesList, page_in_pageInfoArr);
	}
	// Comment the following line
	//  panic("free_block() Not implemented yet");
}

//==================================================================================//
//============================== BONUS FUNCTIONS ===================================//
//==================================================================================//

//===========================
// [1] REALLOCATE BLOCK:
//===========================
void *realloc_block(void *va, uint32 new_size)
{
	// TODO: [PROJECT'25.BONUS#2] KERNEL REALLOC - realloc_block
	// Your code is here
	// Comment the following line
	panic("realloc_block() Not implemented yet");
}
