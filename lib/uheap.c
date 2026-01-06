#include <inc/lib.h>

//==================================================================================//
//============================== GIVEN FUNCTIONS ===================================//
//==================================================================================//

//==============================================
// [1] INITIALIZE USER HEAP:
//==============================================
int __firstTimeFlag = 1;
void uheap_init()
{
    if (__firstTimeFlag)
    {
        initialize_dynamic_allocator(USER_HEAP_START, USER_HEAP_START + DYN_ALLOC_MAX_SIZE);
        uheapPlaceStrategy = sys_get_uheap_strategy();
        uheapPageAllocStart = dynAllocEnd + PAGE_SIZE;
        uheapPageAllocBreak = uheapPageAllocStart;

        __firstTimeFlag = 0;
    }
}

//==============================================
// [2] GET A PAGE FROM THE KERNEL FOR DA:
//==============================================
int get_page(void *va)
{
    int ret = __sys_allocate_page(ROUNDDOWN(va, PAGE_SIZE), PERM_USER | PERM_WRITEABLE | PERM_UHPAGE);
    if (ret < 0)
        panic("get_page() in user: failed to allocate page from the kernel");
    return 0;
}

//==============================================
// [3] RETURN A PAGE FROM THE DA TO KERNEL:
//==============================================
void return_page(void *va)
{
    int ret = __sys_unmap_frame(ROUNDDOWN((uint32)va, PAGE_SIZE));
    if (ret < 0)
        panic("return_page() in user: failed to return a page to the kernel");
}

//==================================================================================//
//============================ REQUIRED FUNCTIONS ==================================//
//==================================================================================//
///////////==============SOME HELPERS==============///////////
typedef struct
{
    uint32 sva;
    uint32 size;
    int used;
} UHeapBlock;

#define MAX_UHEAP_BLOCKS 1024
static UHeapBlock blocks[MAX_UHEAP_BLOCKS];

int find_free_slot()
{
    for (int f = 0; f < MAX_UHEAP_BLOCKS; f++)
        if (blocks[f].size == 0)
        {
            return f;
        }
    return -1;
}

int search_by_address(uint32 va)
{
    for (int f = 0; f < MAX_UHEAP_BLOCKS; f++)
        if (blocks[f].used && blocks[f].sva == va && blocks[f].size > 0)
            return f;
    return -1;
}

int find_exact_fit(uint32 allocateSize)
{
    int exactFit = -1;
    uint32 lowest_addr = 0xFFFFFFFF;

    for (int i = 0; i < MAX_UHEAP_BLOCKS; i++)
    {
        if (!blocks[i].used &&
            blocks[i].size == allocateSize &&
            blocks[i].sva >= uheapPageAllocStart &&
            blocks[i].sva < USER_HEAP_MAX)
        {
            if (blocks[i].sva < lowest_addr)
            {
                exactFit = i;
                lowest_addr = blocks[i].sva;
            }
        }
    }
    return exactFit;
}

int find_worst_fit(uint32 allocateSize)
{
    int worstFit = -1;
    uint32 worstSize = 0;
    uint32 worst_address = 0xFFFFFFFF;

    for (int i = 0; i < MAX_UHEAP_BLOCKS; i++)
    {
        if (!blocks[i].used &&
            blocks[i].size >= allocateSize &&
            blocks[i].sva >= uheapPageAllocStart &&
            blocks[i].sva < USER_HEAP_MAX)
        {
            if (blocks[i].size > worstSize ||
                (blocks[i].size == worstSize && blocks[i].sva < worst_address))
            {
                worstSize = blocks[i].size;
                worstFit = i;
                worst_address = blocks[i].sva;
            }
        }
    }
    return worstFit;
}

//=================================
// [1] ALLOCATE SPACE IN USER HEAP:
//=================================
void *malloc(uint32 size)
{
#if USE_KHEAP
    //==============================================================
    // DON'T CHANGE THIS CODE========================================
    uheap_init();
    if (size == 0)
        return NULL;
    //==============================================================

    if (size <= DYN_ALLOC_MAX_BLOCK_SIZE)
        return alloc_block(size);

    uint32 num_pages = ROUNDUP(size, PAGE_SIZE) / PAGE_SIZE;
    uint32 allocSize = num_pages * PAGE_SIZE;
    uint32 allocVa = 0;

    int targetBlock = find_exact_fit(allocSize);
    if (targetBlock == -1)
    {
        targetBlock = find_worst_fit(allocSize);
    }

    if (targetBlock != -1)
    {
        allocVa = blocks[targetBlock].sva;

        if (blocks[targetBlock].size == allocSize) // nafs el 7aga
        {
            blocks[targetBlock].used = 1;
        }
        else // split
        {
            uint32 remainingSize = blocks[targetBlock].size - allocSize;
            uint32 remainingSVA = blocks[targetBlock].sva + allocSize;

            blocks[targetBlock].size = allocSize;
            blocks[targetBlock].used = 1;

            int freeSlot = find_free_slot(); // el ba2y free
            if (freeSlot != -1)
            {
                blocks[freeSlot].sva = remainingSVA;
                blocks[freeSlot].size = remainingSize;
                blocks[freeSlot].used = 0;
            }
        }

        sys_allocate_user_mem(allocVa, allocSize); // allocate

        return (void *)allocVa;
    }

    if (uheapPageAllocBreak > USER_HEAP_MAX - allocSize) // allocate from break
        return NULL;

    allocVa = uheapPageAllocBreak;

    int idx = find_free_slot();
    if (idx == -1)
        return NULL;

    // update block table
    blocks[idx].sva = allocVa;
    blocks[idx].size = allocSize;
    blocks[idx].used = 1;

    sys_allocate_user_mem(allocVa, allocSize); // allocate

    uheapPageAllocBreak += allocSize;

    return (void *)allocVa;
#else
    panic("not handled when KERN HEAP is disabled");
#endif
}

//=================================
// [2] FREE SPACE FROM USER HEAP:
//=================================

void free(void *virtual_address)
{
    // TODO: [PROJECT'25.IM#2] USER HEAP - #3 free
    // Your code is here
    // Comment the following line
    //  panic("free() is not implemented yet...!!");
#if USE_KHEAP
    uheap_init();

    if (virtual_address == NULL)
    {
        return;
    }

    uint32 va = (uint32)virtual_address;

    if (va >= USER_HEAP_START && va < USER_HEAP_START + DYN_ALLOC_MAX_BLOCK_SIZE)
    {
        free_block(virtual_address);
        return;
    }

    if (va >= uheapPageAllocStart && va < USER_HEAP_MAX)
    {
        uint32 roundedvaddress = ROUNDDOWN(va, PAGE_SIZE);
        int index = search_by_address(roundedvaddress);

        if (index == -1)
        {
            panic("free(): invalid address, not found in block table!");
        }

        if (!blocks[index].used)
        {
            panic("free(): double free detected!");
        }

        uint32 size = blocks[index].size;

        blocks[index].used = 0;

        // merge adjacent free blocks
        for (int i = 0; i < MAX_UHEAP_BLOCKS; i++)
        {
            if (!blocks[i].used && blocks[i].size > 0)
            {
                for (int j = 0; j < MAX_UHEAP_BLOCKS; j++)
                {
                    if (i != j && !blocks[j].used && blocks[j].size > 0)
                    {
                        uint32 end_i = blocks[i].sva + blocks[i].size;
                        if (end_i == blocks[j].sva)
                        {
                            blocks[i].size += blocks[j].size;
                            blocks[j].size = 0;
                            blocks[j].sva = 0;
                        }
                    }
                }
            }
        }
        int changed = 1;
        while (changed) // fix and adjust the break
        {
            changed = 0;
            for (int i = 0; i < MAX_UHEAP_BLOCKS; i++)
            {
                if (!blocks[i].used && blocks[i].size > 0)
                {
                    uint32 end = blocks[i].sva + blocks[i].size;
                    if (end == uheapPageAllocBreak)
                    {
                        uheapPageAllocBreak = blocks[i].sva;
                        blocks[i].size = 0;
                        blocks[i].sva = 0;
                        changed = 1;
                        break;
                    }
                }
            }
        }

        sys_free_user_mem(roundedvaddress, size);

        return;
    }

#endif
}


//=================================
// [3] ALLOCATE SHARED VARIABLE:
//=================================
void *smalloc(char *sharedVarName, uint32 size, uint8 isWritable)
{
#if USE_KHEAP
    //==============================================================
    // DON'T CHANGE THIS CODE========================================
    uheap_init();
    if (size == 0)
        return NULL;
    //==============================================================
    // TODO: [PROJECT'25.IM#3] SHARED MEMORY - #2 smalloc
    // Custom-Fit Allocation
    uint32 allocSize = ROUNDUP(size, PAGE_SIZE);
    int numb_pages = allocSize / PAGE_SIZE;
    uint32 virtual_address;
    int targetBlock = find_exact_fit(allocSize);
    if (targetBlock == -1)
    {
        targetBlock = find_worst_fit(allocSize);
    }

    if (targetBlock != -1)
    {
        virtual_address = blocks[targetBlock].sva;

        if (blocks[targetBlock].size == allocSize) // nafs el 7aga
        {
            blocks[targetBlock].used = 1;
        }
        else // split
        {
            uint32 remainingSize = blocks[targetBlock].size - allocSize;
            uint32 remainingSVA = blocks[targetBlock].sva + allocSize;

            blocks[targetBlock].size = allocSize;
            blocks[targetBlock].used = 1;

            int freeSlot = find_free_slot(); // el ba2y free
            if (freeSlot != -1)
            {
                blocks[freeSlot].sva = remainingSVA;
                blocks[freeSlot].size = remainingSize;
                blocks[freeSlot].used = 0;
            }
        }

        char tst = sys_create_shared_object(sharedVarName, size, isWritable, (void *)virtual_address);
        if (tst != E_SHARED_MEM_EXISTS && tst != E_NO_SHARE)
        {
            return (void *)virtual_address;
        }
        else
        {
            return NULL;
        }
    }

    if (uheapPageAllocBreak + allocSize > USER_HEAP_MAX) // allocate from break
        return NULL;

    virtual_address = uheapPageAllocBreak;

    int idx = find_free_slot();
    if (idx == -1)
        return NULL;

    // update block table
    blocks[idx].sva = virtual_address;
    blocks[idx].size = allocSize;
    blocks[idx].used = 1;

    uheapPageAllocBreak += allocSize;
    char tst = sys_create_shared_object(sharedVarName, size, isWritable, (void *)virtual_address);
    if (tst != E_SHARED_MEM_EXISTS && tst != E_NO_SHARE)
    {
        return (void *)virtual_address;
    }
    else
    {
        return NULL;
    }
#else
    panic("not handled when KERN HEAP is disabled");
#endif
}

//========================================
// [4] SHARE ON ALLOCATED SHARED VARIABLE:
//========================================
void *sget(int32 ownerEnvID, char *sharedVarName)
{
    //==============================================================
    // DON'T CHANGE THIS CODE========================================
    uheap_init();
//==============================================================

// TODO: [PROJECT'25.IM#3] SHARED MEMORY - #4 sget
#if USE_KHEAP
    uint32 virtual_address;
    int size_of_shared_object = sys_size_of_shared_object(ownerEnvID, sharedVarName);
    if ((char)size_of_shared_object != E_SHARED_MEM_NOT_EXISTS)
    {
        uint32 allocSize = ROUNDUP(size_of_shared_object, PAGE_SIZE);
        int numb_pages = allocSize / PAGE_SIZE;
        uint32 virtual_address;
        int targetBlock = find_exact_fit(allocSize);
        if (targetBlock == -1)
        {
            targetBlock = find_worst_fit(allocSize);
        }

        if (targetBlock != -1)
        {
            virtual_address = blocks[targetBlock].sva;

            if (blocks[targetBlock].size == allocSize) // nafs el 7aga
            {
                blocks[targetBlock].used = 1;
            }
            else // split
            {
                uint32 remainingSize = blocks[targetBlock].size - allocSize;
                uint32 remainingSVA = blocks[targetBlock].sva + allocSize;

                blocks[targetBlock].size = allocSize;
                blocks[targetBlock].used = 1;

                int freeSlot = find_free_slot(); // el ba2y free
                if (freeSlot != -1)
                {
                    blocks[freeSlot].sva = remainingSVA;
                    blocks[freeSlot].size = remainingSize;
                    blocks[freeSlot].used = 0;
                }
            }
            int tst = sys_get_shared_object(ownerEnvID, sharedVarName, (void *)virtual_address);
            if ((char)tst != E_SHARED_MEM_NOT_EXISTS)
            {
                return (void *)virtual_address;
            }
            else
            {
                return NULL;
            }
        }

        if (uheapPageAllocBreak + allocSize > USER_HEAP_MAX) // allocate from break
            return NULL;

        virtual_address = uheapPageAllocBreak;

        int idx = find_free_slot();
        if (idx == -1)
            return NULL;

        // update block table
        blocks[idx].sva = virtual_address;
        blocks[idx].size = allocSize;
        blocks[idx].used = 1;

        uheapPageAllocBreak += allocSize;
        int tst = sys_get_shared_object(ownerEnvID, sharedVarName, (void *)virtual_address);
        if ((char)tst != E_SHARED_MEM_NOT_EXISTS)
        {
            return (void *)virtual_address;
        }
        else
        {
            return NULL;
        }
    }
    return NULL;
#else
    panic("not handled when KERN HEAP is disabled");
#endif
    // Comment the following line
    //  panic("sget() is not implemented yet...!!");
}
//==================================================================================//
//============================== BONUS FUNCTIONS ===================================//
//==================================================================================//

//=================================
// REALLOC USER SPACE:
//=================================
//	Attempts to resize the allocated space at "virtual_address" to "new_size" bytes,
//	possibly moving it in the heap.
//	If successful, returns the new virtual_address, in which case the old virtual_address must no longer be accessed.
//	On failure, returns a null pointer, and the old virtual_address remains valid.

//	A call with virtual_address = null is equivalent to malloc().
//	A call with new_size = zero is equivalent to free().

//  Hint: you may need to use the sys_move_user_mem(...)
//		which switches to the kernel mode, calls move_user_mem(...)
//		in "kern/mem/chunk_operations.c", then switch back to the user mode here
//	the move_user_mem() function is empty, make sure to implement it.
void *realloc(void *virtual_address, uint32 new_size)
{
    //==============================================================
    // DON'T CHANGE THIS CODE========================================
    uheap_init();
    //==============================================================
    panic("realloc() is not implemented yet...!!");
}

//=================================
// FREE SHARED VARIABLE:
//=================================
//	This function frees the shared variable at the given virtual_address
//	To do this, we need to switch to the kernel, free the pages AND "EMPTY" PAGE TABLES
//	from main memory then switch back to the user again.
//
//	use sys_delete_shared_object(...); which switches to the kernel mode,
//	calls delete_shared_object(...) in "shared_memory_manager.c", then switch back to the user mode here
//	the delete_shared_object() function is empty, make sure to implement it.
void sfree(void *virtual_address)
{
    // TODO: [PROJECT'25.BONUS#5] EXIT #2 - sfree
    // Your code is here
    // Comment the following line
    panic("sfree() is not implemented yet...!!");

    //	1) you should find the ID of the shared variable at the given address
    //	2) you need to call sys_freeSharedObject()
}

//==================================================================================//
//========================== MODIFICATION FUNCTIONS ================================//
//==================================================================================//
