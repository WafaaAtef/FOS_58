#include "kheap.h"
#include <inc/memlayout.h>
#include <inc/dynamic_allocator.h>
#include <kern/conc/sleeplock.h>
#include <kern/proc/user_environment.h>
#include <kern/mem/memory_manager.h>
#include "../conc/kspinlock.h"

/// global variables ////////////////////////////////////////////////////////////
uint32 kheapPageAllocStart = 0;
uint32 kheapPageAllocBreak = 0;
uint32 kheapPlacementStrategy = 0;
int numOfKheapVACalls = 0;
struct kspinlock kheap_lock;

typedef struct BlockInfo
{
    uint32 va;
    uint32 num_pages;
    bool is_allocated; // 1 yeb2a ma7gooz 8er keda fady
} BlockInfo;

#define MAX_BLOCKS 2048
static BlockInfo block_table[MAX_BLOCKS];

//==================================================================================//
//============================== GIVEN FUNCTIONS ===================================//
//==================================================================================//

//==============================================
// [1] INITIALIZE KERNEL HEAP:
//==============================================
// TODO: [PROJECT'25.GM#2] KERNEL HEAP - #0 kheap_init [GIVEN]
// Remember to initialize locks (if any)
void kheap_init()
{
    //==================================================================================
    // DON'T CHANGE THESE LINES==========================================================
    //==================================================================================
    {
        initialize_dynamic_allocator(KERNEL_HEAP_START, KERNEL_HEAP_START + DYN_ALLOC_MAX_SIZE);
        set_kheap_strategy(KHP_PLACE_CUSTOMFIT);
        kheapPageAllocStart = dynAllocEnd + PAGE_SIZE;
        kheapPageAllocBreak = kheapPageAllocStart;

        // cprintf("kheap_init: kheapPageAllocStart = %x, kheapPageAllocBreak = %x\n",kheapPageAllocStart, kheapPageAllocBreak);
        init_kspinlock(&kheap_lock, "kheap_lock");
    }
    //==================================================================================
    //==================================================================================
}

//==============================================
// [2] GET A PAGE FROM THE KERNEL FOR DA:
//==============================================

int get_page(void *va)
{
    int ret = alloc_page(ptr_page_directory, ROUNDDOWN((uint32)va, PAGE_SIZE), PERM_WRITEABLE, 1);
    if (ret < 0)
        panic("get_page() in kern: failed to allocate page from the kernel");
    return 0;
}

//==============================================
// [3] RETURN A PAGE FROM THE DA TO KERNEL:
//==============================================
void return_page(void *va)
{
    unmap_frame(ptr_page_directory, ROUNDDOWN((uint32)va, PAGE_SIZE));
}

//==================================================================================//
//=================================== helpers=======================================//
//==================================================================================//

static void compact_table()
{ // table fyh el blocks and pages to be sorted
    int write = 0;
    for (int f = 0; f < MAX_BLOCKS; ++f)
    {
        if (block_table[f].num_pages > 0)
        {
            if (write != f)
            {
                block_table[write] = block_table[f];
                block_table[f].num_pages = 0;
                block_table[f].va = 0;
                block_table[f].is_allocated = 0;
            }
            ++write;
        }
    }
    for (int f = write; f < MAX_BLOCKS; ++f)
    {
        block_table[f].num_pages = 0;
        block_table[f].va = 0;
        block_table[f].is_allocated = 0;
    }
}
static void sort_table_by_va()
{
    compact_table(); // benrateb 3ala 7asb el address e b3dein 7ot fy el table
    for (int f = 1; f < MAX_BLOCKS; ++f)
    {
        if (block_table[f].num_pages == 0)
            break;
        BlockInfo key = block_table[f];
        int e = f - 1;
        while (e >= 0 && block_table[e].num_pages > 0 && block_table[e].va > key.va)
        {
            block_table[e + 1] = block_table[e];
            e--;
        }
        block_table[e + 1] = key;
    }
}
static BlockInfo *find_empty_slot()
{ // search
    for (int k = 0; k < MAX_BLOCKS; ++k)
    {
        if (block_table[k].num_pages == 0)
            return &block_table[k];
    }
    return NULL;
}
static void remove_block(BlockInfo *fblock)
{
    if (!fblock)
        return;
    fblock->va = 0;
    fblock->num_pages = 0;
    fblock->is_allocated = 0;
}
static BlockInfo *add_block_sorted(uint32 va, uint32 num_pages, bool allocated)
{ // rateb el blocks
    BlockInfo *fslot = find_empty_slot();
    if (!fslot)
        panic("kheap: block table full");
    fslot->va = va;
    fslot->num_pages = num_pages;
    fslot->is_allocated = allocated;
    sort_table_by_va();
    return fslot;
}
static BlockInfo *find_allocated_block(uint32 va)
{
    for (int f = 0; f < MAX_BLOCKS; ++f)
    {
        if (block_table[f].num_pages > 0 && block_table[f].is_allocated && block_table[f].va == va)
        {
            return &block_table[f];
        }
    }
    return NULL;
}
static BlockInfo *find_exact_fit(uint32 num_pages)
{ // dawar 3ala el fit el mazboota belzabt
    BlockInfo *best = NULL;
    uint32 best_addr = 0xFFFFFFFF;

    for (int k = 0; k < MAX_BLOCKS; k++)
    {
        if (!block_table[k].is_allocated &&
            block_table[k].num_pages == num_pages)
        {
            if (block_table[k].va < best_addr)
            {
                best = &block_table[k];
                best_addr = block_table[k].va;
            }
        }
    }
    return best;
}
static BlockInfo *find_worst_fit(uint32 num_pages)
{ // dawar 3al a2al fit monasba
    BlockInfo *worst = NULL;
    uint32 worst_size = 0;
    uint32 worst_addr = 0xFFFFFFFF;

    for (int i = 0; i < MAX_BLOCKS; i++)
    {
        if (!block_table[i].is_allocated &&
            block_table[i].num_pages >= num_pages)
        {
            if (block_table[i].num_pages > worst_size ||
                (block_table[i].num_pages == worst_size &&
                 block_table[i].va < worst_addr))
            {
                worst = &block_table[i];
                worst_size = block_table[i].num_pages;
                worst_addr = block_table[i].va;
            }
        }
    }
    return worst;
}
static void merge_free_blocks()
{
    sort_table_by_va(); // sort
    int e = 0;          // e is write
    for (int f = 0; f < MAX_BLOCKS; ++f)
    { // f ya3ni read
        if (block_table[f].num_pages == 0)
            break;

        if (block_table[f].is_allocated)
        {
            if (e != f)
            { // el ma7gooz sebeeh
                block_table[e] = block_table[f];
            }
            e++;
        }
        else
        {
            if (e > 0 && !block_table[e - 1].is_allocated)
            {
                uint32 prev_end = block_table[e - 1].va +
                                  block_table[e - 1].num_pages * PAGE_SIZE;
                if (prev_end == block_table[f].va)
                {
                    block_table[e - 1].num_pages += block_table[f].num_pages; // merge m3 elly 2abloo
                    continue;
                }
            }
            if (e != f)
            { // msh haynfa3 ymerge
                block_table[e] = block_table[f];
            }
            e++;
        }
    }
    for (int k = e; k < MAX_BLOCKS; ++k)
    { // emsa7 el entries el ba2ya
        block_table[k].va = 0;
        block_table[k].num_pages = 0;
        block_table[k].is_allocated = 0;
    }
}
//==================================================================================//
//============================ REQUIRED FUNCTIONS ==================================//
//==================================================================================//

//===================================
// [1] ALLOCATE SPACE IN KERNEL HEAP:
//===================================
void *kmalloc(unsigned int fsize)
{
    // TODO: [PROJECT'25.GM#2] KERNEL HEAP - #3 kmalloc
    // Your code is here
    // Comment the following line
    //  panic("kMALLOC() is not implemented yet...!!");
    if (fsize == 0)
        return NULL;

    if (fsize <= DYN_ALLOC_MAX_BLOCK_SIZE)
    { // small to dynamic alloc
        return alloc_block(fsize);
    }

    uint32 num_pages = ROUNDUP(fsize, PAGE_SIZE) / PAGE_SIZE;
    uint32 alloc_size = num_pages * PAGE_SIZE;
    uint32 alloc_addr = 0;

    acquire_kspinlock(&kheap_lock);

    BlockInfo *fblock = find_exact_fit(num_pages); // dawar 3ala best fit then worst
    if (fblock == NULL)
    {
        fblock = find_worst_fit(num_pages);
    }

    if (fblock != NULL)
    {
        alloc_addr = fblock->va;

        if (fblock->num_pages == num_pages)
        {
            fblock->is_allocated = 1;
        }
        else
        { // ne2sem el block
            uint32 remaining_pages = fblock->num_pages - num_pages;
            uint32 remaining_va = fblock->va + num_pages * PAGE_SIZE;
            fblock->num_pages = num_pages;
            fblock->is_allocated = 1;
            add_block_sorted(remaining_va, remaining_pages, 0);
        }

        for (uint32 i = 0; i < num_pages; ++i)
        { // map
            uint32 page_va = alloc_addr + i * PAGE_SIZE;
            int ret = alloc_page(ptr_page_directory, page_va, PERM_WRITEABLE, 1);
            if (ret < 0)
            {
                for (uint32 j = 0; j < i; ++j)
                {
                    unmap_frame(ptr_page_directory, alloc_addr + j * PAGE_SIZE);
                }
                BlockInfo *b = find_allocated_block(alloc_addr);
                if (b)
                    b->is_allocated = 0;
                merge_free_blocks();
                release_kspinlock(&kheap_lock);
                return NULL;
            }
        }
    }
    else
    {
        if (kheapPageAllocBreak + alloc_size > KERNEL_HEAP_MAX)
        { // allocate from break
            release_kspinlock(&kheap_lock);
            return NULL;
        }
        alloc_addr = kheapPageAllocBreak;
        for (uint32 i = 0; i < num_pages; ++i)
        {
            uint32 page_va = alloc_addr + i * PAGE_SIZE;
            if (page_va >= KERNEL_HEAP_MAX)
            {
                // Rollback
                for (uint32 j = 0; j < i; ++j)
                {
                    unmap_frame(ptr_page_directory, alloc_addr + j * PAGE_SIZE);
                }
                release_kspinlock(&kheap_lock);
                return NULL;
            }
            int ret = alloc_page(ptr_page_directory, page_va, PERM_WRITEABLE, 1);
            if (ret < 0)
            {
                for (uint32 j = 0; j < i; ++j)
                {
                    unmap_frame(ptr_page_directory, alloc_addr + j * PAGE_SIZE);
                }
                release_kspinlock(&kheap_lock);
                return NULL;
            }
        }
        add_block_sorted(alloc_addr, num_pages, 1);
        kheapPageAllocBreak += alloc_size;
    }
    sort_table_by_va();
    release_kspinlock(&kheap_lock);
    return (void *)alloc_addr;
}

//=================================
// [2] FREE SPACE FROM KERNEL HEAP:
//=================================

void kfree(void *virtual_address)
{
    // TODO: [PROJECT'25.GM#2] KERNEL HEAP - #2 kfree
    // Your code is here
    // Comment the following line
    //  panic("kfree() is not implemented yet...!!");
    if (virtual_address == NULL)
        return;
    uint32 fva = (uint32)virtual_address;

    if (fva >= KERNEL_HEAP_START && fva < KERNEL_HEAP_START + DYN_ALLOC_MAX_SIZE)
    { // small with dynm alloc
        if (fva >= dynAllocStart && fva < dynAllocEnd)
        {
            free_block(virtual_address);
        }
        return;
    }

    uint32 block_start = ROUNDDOWN(fva, PAGE_SIZE);
    acquire_kspinlock(&kheap_lock);

    BlockInfo *info = find_allocated_block(block_start);
    if (info == NULL)
    {
        release_kspinlock(&kheap_lock);
        return;
    }
    uint32 num_pages = info->num_pages;
    for (uint32 i = 0; i < num_pages; ++i)
    { // Unmap
        uint32 page_va = block_start + i * PAGE_SIZE;
        unmap_frame(ptr_page_directory, page_va);
    }

    info->is_allocated = 0; // FREE
    merge_free_blocks();    // elly gamb ba3d merged
    sort_table_by_va();

    int iterations = 0;
    while (iterations < MAX_BLOCKS)
    { // emsa7 kolo
        iterations++;
        bool found = 0;
        for (int i = 0; i < MAX_BLOCKS; ++i)
        {
            if (block_table[i].num_pages == 0)
                break;
            if (!block_table[i].is_allocated)
            {
                uint32 block_end = block_table[i].va + block_table[i].num_pages * PAGE_SIZE;
                if (block_end == kheapPageAllocBreak)
                {
                    // Found a free block at the break
                    kheapPageAllocBreak = block_table[i].va;
                    remove_block(&block_table[i]);
                    sort_table_by_va();
                    found = 1;
                    break; // restart
                }
            }
        }
        if (!found)
            break; // check en mafish tany
    }

    release_kspinlock(&kheap_lock);
}

//=================================
// [3] FIND VA OF GIVEN PA:
//=================================
unsigned int kheap_virtual_address(unsigned int physical_address)
{
    struct FrameInfo *currentFrame = to_frame_info(physical_address);

    if (currentFrame->virtualAddress != 0)
    {
        unsigned int offset = physical_address % PAGE_SIZE;
        return currentFrame->virtualAddress + offset;
    }

    return 0;
}

//=================================
// [4] FIND PA OF GIVEN VA:
//=================================
unsigned int kheap_physical_address(unsigned int virtual_address)
{
    if (virtual_address < KERNEL_HEAP_START || virtual_address >= KERNEL_HEAP_MAX)
        return 0;
    uint32 *ptr_page_table = NULL;
    int StAtuS = get_page_table(ptr_page_directory, virtual_address, &ptr_page_table);
    if (StAtuS == TABLE_NOT_EXIST || ptr_page_table == NULL)
        return 0;
    uint32 paggeTabIndxx = (virtual_address >> 12) & 1023;
    uint32 paggeTABLEntr = ptr_page_table[paggeTabIndxx];
    if ((paggeTABLEntr & 1) == 0)
        return 0;
    uint32 fRameNUM = paggeTABLEntr >> 12;
    uint32 StartOFphyADdRSS = fRameNUM * PAGE_SIZE;
    uint32 ofcet = virtual_address & (PAGE_SIZE - 1);
    uint32 physical_address = StartOFphyADdRSS + ofcet;
    return physical_address;
}
//=================================================================================//
//============================== BONUS FUNCTION ===================================//
//=================================================================================//

extern __inline__ uint32 get_block_size(void *va);

void *krealloc(void *virtual_address, unsigned int new_size)
{
//	Attempts to resize the allocated space at "virtual_address" to "new_size" bytes,
//	possibly moving it in the heap.
//	If successful, returns the new virtual_address, in which case the old virtual_address must no longer be accessed.
//	On failure, returns a null pointer, and the old virtual_address remains valid.

//	A call with virtual_address = null is equivalent to kmalloc().
//	A call with new_size = zero is equivalent to kfree().

    if (virtual_address == NULL){//msh byshawer 3ala haga yeb2a gedida
        return kmalloc(new_size);
    }
    if (new_size == 0)//law mafish t8eer fel size emsa7
    {
        kfree(virtual_address);
        return NULL;
    }

    uint32 old_size = get_block_size(virtual_address);//get old block

    if (new_size <= old_size){
        return virtual_address;
    }

    void* new_va = kmalloc(new_size);//allocate new if its big
    if (!new_va){
        return NULL;
    }

    uint32 copy = old_size;//copy old data
    if (copy > new_size){
        copy = new_size;
    }
    memcpy(new_va, virtual_address, copy);
    kfree(virtual_address);//free old one

    return new_va;
}
