/*
 * fault_handler.c
 *
 *  Created on: Oct 12, 2022
 *      Author: HP
 */

#include "trap.h"
#include <kern/proc/user_environment.h>
#include <kern/cpu/sched.h>
#include <kern/cpu/cpu.h>
#include <kern/disk/pagefile_manager.h>
#include <kern/mem/memory_manager.h>
#include <kern/mem/kheap.h>

// 2014 Test Free(): Set it to bypass the PAGE FAULT on an instruction with this length and continue executing the next one
//  0 means don't bypass the PAGE FAULT
uint8 bypassInstrLength = 0;

//===============================
// REPLACEMENT STRATEGIES
//===============================
// 2020
void setPageReplacmentAlgorithmLRU(int LRU_TYPE)
{
	assert(LRU_TYPE == PG_REP_LRU_TIME_APPROX || LRU_TYPE == PG_REP_LRU_LISTS_APPROX);
	_PageRepAlgoType = LRU_TYPE;
}
void setPageReplacmentAlgorithmCLOCK() { _PageRepAlgoType = PG_REP_CLOCK; }
void setPageReplacmentAlgorithmFIFO() { _PageRepAlgoType = PG_REP_FIFO; }
void setPageReplacmentAlgorithmModifiedCLOCK() { _PageRepAlgoType = PG_REP_MODIFIEDCLOCK; }
 void setPageReplacmentAlgorithmDynamicLocal() { _PageRepAlgoType = PG_REP_DYNAMIC_LOCAL; }
 void setPageReplacmentAlgorithmNchanceCLOCK(int PageWSMaxSweeps)
{
	_PageRepAlgoType = PG_REP_NchanceCLOCK;
	page_WS_max_sweeps = PageWSMaxSweeps;
}
 void setFASTNchanceCLOCK(bool fast) { FASTNchanceCLOCK = fast; };
 void setPageReplacmentAlgorithmOPTIMAL() { _PageRepAlgoType = PG_REP_OPTIMAL; };

// 2020
uint32 isPageReplacmentAlgorithmLRU(int LRU_TYPE) { return _PageRepAlgoType == LRU_TYPE ? 1 : 0; }
uint32 isPageReplacmentAlgorithmCLOCK()
{
	if (_PageRepAlgoType == PG_REP_CLOCK)
		return 1;
	return 0;
}
uint32 isPageReplacmentAlgorithmFIFO()
{
	if (_PageRepAlgoType == PG_REP_FIFO)
		return 1;
	return 0;
}
uint32 isPageReplacmentAlgorithmModifiedCLOCK()
{
	if (_PageRepAlgoType == PG_REP_MODIFIEDCLOCK)
		return 1;
	return 0;
}
 uint32 isPageReplacmentAlgorithmDynamicLocal()
{
	if (_PageRepAlgoType == PG_REP_DYNAMIC_LOCAL)
		return 1;
	return 0;
}
 uint32 isPageReplacmentAlgorithmNchanceCLOCK()
{
	if (_PageRepAlgoType == PG_REP_NchanceCLOCK)
		return 1;
	return 0;
}
 uint32 isPageReplacmentAlgorithmOPTIMAL()
{
	if (_PageRepAlgoType == PG_REP_OPTIMAL)
		return 1;
	return 0;
}

//===============================
// PAGE BUFFERING
//===============================
void enableModifiedBuffer(uint32 enableIt) { _EnableModifiedBuffer = enableIt; }
uint8 isModifiedBufferEnabled() { return _EnableModifiedBuffer; }

void enableBuffering(uint32 enableIt) { _EnableBuffering = enableIt; }
uint8 isBufferingEnabled() { return _EnableBuffering; }

void setModifiedBufferLength(uint32 length) { _ModifiedBufferLength = length; }
uint32 getModifiedBufferLength() { return _ModifiedBufferLength; }

//===============================
// FAULT HANDLERS
//===============================

//==================
// [0] INIT HANDLER:
//==================
void fault_handler_init()
{
	// setPageReplacmentAlgorithmLRU(PG_REP_LRU_TIME_APPROX);
	// setPageReplacmentAlgorithmOPTIMAL();
	setPageReplacmentAlgorithmCLOCK();
	// setPageReplacmentAlgorithmModifiedCLOCK();
	enableBuffering(0);
	enableModifiedBuffer(0);
	setModifiedBufferLength(1000);
}
//==================
// [1] MAIN HANDLER:
//==================
//2022/
uint32 last_eip = 0;
uint32 before_last_eip = 0;
uint32 last_fault_va = 0;
uint32 before_last_fault_va = 0;
int8 num_repeated_fault = 0;
extern uint32 sys_calculate_free_frames();

struct Env *last_faulted_env = NULL;
void fault_handler(struct Trapframe *tf)
{
	//
	// Read processor's CR2 register to find the faulting address
	uint32 fault_va = rcr2();
	// cprintf("*Faulted VA = %x*\n", fault_va);
	//	print_trapframe(tf);
	//

	// If same fault va for 3 times, then panic
	// UPDATE: 3 FAULTS MUST come from the same environment (or the kernel)
	struct Env *cur_env = get_cpu_proc();
	if (last_fault_va == fault_va && last_faulted_env == cur_env)
	{
		num_repeated_fault++;
		if (num_repeated_fault == 3)
		{
			print_trapframe(tf);
			panic("Failed to handle fault! fault @ at va = %x from eip = %x causes va (%x) to be faulted for 3 successive times\n", before_last_fault_va, before_last_eip, fault_va);
		}
	}
	else
	{
		before_last_fault_va = last_fault_va;
		before_last_eip = last_eip;
		num_repeated_fault = 0;
	}
	last_eip = (uint32)tf->tf_eip;
	last_fault_va = fault_va;
	last_faulted_env = cur_env;
	//
	// 2017: Check stack overflow for Kernel
	int userTrap = 0;
	if ((tf->tf_cs & 3) == 3)
	{
		userTrap = 1;
	}
	if (!userTrap)
	{
		struct cpu *c = mycpu();
		// cprintf("trap from KERNEL\n");
		if (cur_env && fault_va >= (uint32)cur_env->kstack && fault_va < (uint32)cur_env->kstack + PAGE_SIZE)
			panic("User Kernel Stack: overflow exception!");
		else if (fault_va >= (uint32)c->stack && fault_va < (uint32)c->stack + PAGE_SIZE)
			panic("Sched Kernel Stack of CPU #%d: overflow exception!", c - CPUS);
#if USE_KHEAP
		if (fault_va >= KERNEL_HEAP_MAX)
			panic("Kernel: heap overflow exception!");
#endif
	}
	// 2017: Check stack underflow for User
	else
	{
		// cprintf("trap from USER\n");
		if (fault_va >= USTACKTOP && fault_va < USER_TOP)
			panic("User: stack underflow exception!");
	}

	// get a pointer to the environment that caused the fault at runtime
	// cprintf("curenv = %x\n", curenv);
	struct Env *faulted_env = cur_env;
	if (faulted_env == NULL)
	{
		cprintf("\nFaulted VA = %x\n", fault_va);
		print_trapframe(tf);
		panic("faulted env == NULL!");
	}
	// check the faulted address, is it a table or not ?
	// If the directory entry of the faulted address is NOT PRESENT then
	if ((faulted_env->env_page_directory[PDX(fault_va)] & PERM_PRESENT) != PERM_PRESENT)
	{
		faulted_env->tableFaultsCounter++;
		table_fault_handler(faulted_env, fault_va);
	}
	else
	{
		if (userTrap)
		{
			//============================================================================================/
			// TODO: [PROJECT'25.GM#3] FAULT HANDLER I - #2 Check for invalid pointers
			//(e.g. pointing to unmarked user heap page, kernel or wrong access rights),
			// your code is here
			//============================================================================================/

			uint32 tfperm58 = pt_get_page_permissions(faulted_env->env_page_directory, fault_va);

			uint32 zeros_hexEman = 0x00000000;

			if ((tfperm58 & PERM_USER) == zeros_hexEman && (tfperm58 & PERM_PRESENT) == PERM_PRESENT)
			{
				// compare the pointers first case the address not in the kernel rigon
				env_exit();
			}
			else if (fault_va >= USER_HEAP_START && fault_va <= USER_HEAP_MAX)
			{
				if ((tfperm58 & PERM_UHPAGE) == zeros_hexEman)
				{
					env_exit();
				}
			}
			else if ((tfperm58 & PERM_WRITEABLE) == zeros_hexEman && (tfperm58 & PERM_PRESENT) == PERM_PRESENT)
			{
				env_exit();
			}
		}

		/*2022: Check if fault due to Access Rights */
		int perms = pt_get_page_permissions(faulted_env->env_page_directory, fault_va);
		if (perms & PERM_PRESENT)
			panic("Page @va=%x is exist! page fault due to violation of ACCESS RIGHTS\n", fault_va);
		//============================================================================================/

		// we have normal page fault =============================================================
		faulted_env->pageFaultsCounter++;

		//				cprintf("[%08s] user PAGE fault va %08x\n", faulted_env->prog_name, fault_va);
		//				cprintf("\nPage working set BEFORE fault handler...\n");
		//				env_page_ws_print(faulted_env);
		// int ffb = sys_calculate_free_frames();

		if (isBufferingEnabled())
		{
			__page_fault_handler_with_buffering(faulted_env, fault_va);
		}
		else
		{
			page_fault_handler(faulted_env, fault_va);
		}

		//		cprintf("\nPage working set AFTER fault handler...\n");
		//		env_page_ws_print(faulted_env);
		//		int ffa = sys_calculate_free_frames();
		//		cprintf("fault handling @%x: difference in free frames (after - before = %d)\n", fault_va, ffa - ffb);
	}

	/*/
	// Refresh the TLB cache
	tlbflush();
	/*/
}

//=========================
// [2] TABLE FAULT HANDLER:
//=========================
void table_fault_handler(struct Env *curenv, uint32 fault_va)
{
	// panic("table_fault_handler() is not implemented yet...!!");
	// Check if it's a stack page
	uint32 *ptr_table;
#if USE_KHEAP
	{
		ptr_table = create_page_table(curenv->env_page_directory, (uint32)fault_va);
	}
#else
	{
		__static_cpt(curenv->env_page_directory, (uint32)fault_va, &ptr_table);
	}
#endif
}

//=========================
// [3] PAGE FAULT HANDLER:
//=========================
/* Calculate the number of page faults according th the OPTIMAL replacement strategy
 * Given:
 * 	1. Initial Working Set List (that the process started with)
 * 	2. Max Working Set Size
 * 	3. Page References List (contains the stream of referenced VAs till the process finished)
 *
 * 	IMPORTANT: This function SHOULD NOT change any of the given lists
 */
struct victem
{
	uint32 index;
	unsigned int va;
	LIST_ENTRY(victem)
	prev_next_info;
};
LIST_HEAD(victemList, victem);

struct WS_List dummyWs;
struct victemList vicList;
int get_optimal_num_faults(struct WS_List *initWorkingSet, int maxWSSize, struct PageRef_List *pageReferences)
{
	// TODO: [PROJECT'25.IM#1] FAULT HANDLER II - #2 get_optimal_num_faults
	// Your code is here

#if USE_KHEAP

	int faultNum = 0;
	int rsize = LIST_SIZE(&(dummyWs));

	// remove the dummy WS
	if (rsize != 0)
	{
		struct WorkingSetElement *dwse2;
		LIST_FOREACH(dwse2, &(dummyWs))
		{
			LIST_REMOVE(&(dummyWs), dwse2);
			kfree(dwse2);
		}
	}
	struct WorkingSetElement *wse;
	LIST_FOREACH(wse, initWorkingSet)
	{
		assert(wse->virtual_address >= 0 && wse->virtual_address < USER_TOP);
		struct WorkingSetElement *dwsele = kmalloc(sizeof(struct WorkingSetElement));
		if (dwsele == NULL)
		{
			panic("can't create a new WS element");
		}
		dwsele->virtual_address = ROUNDDOWN(wse->virtual_address, PAGE_SIZE);
		dwsele->sweeps_counter = 0;
		dwsele->time_stamp = 0x00000000;
		LIST_INSERT_TAIL(&(dummyWs), dwsele);
	}

	struct WorkingSetElement *dwse0;
	struct PageRefElement *refEle;
	LIST_FOREACH(refEle, pageReferences)
	{
		bool found = 0;

		LIST_FOREACH(dwse0, &(dummyWs))
		{
			if (refEle->virtual_address == dwse0->virtual_address)
			{
				found = 1;
				break;
			}
		}
		if (found == 1)
		{
			continue;
		}
		int dsize = LIST_SIZE(&(dummyWs));
		if (dummyWs.size == maxWSSize)
		{
			struct WorkingSetElement *dwse;
			LIST_FOREACH(dwse, &(dummyWs))
			{

				int dist = -1;
				int currentDist = 0;
				struct PageRefElement *nextRef = LIST_NEXT(refEle);
				while (nextRef != NULL)
				{
					if (dwse->virtual_address == nextRef->virtual_address)
					{
						dist = currentDist;
						break;
					}
					currentDist++;
					nextRef = LIST_NEXT(nextRef);
				}
				struct victem *vict = kmalloc(sizeof(struct victem));
				vict->va = dwse->virtual_address;
				vict->index = dist;
				LIST_INSERT_TAIL(&(vicList), vict);
			}
			// choose the victem

			bool nullVict = 0;
			//  struct victem *first = LIST_FIRST(&vicList);
			struct victem *vict2;
			vict2 = LIST_FIRST(&(vicList));
			int max = vict2->index;
			unsigned int victVa = vict2->va;
			while (vict2 != NULL)
			{
				if (vict2->index == -1)
				{
					victVa = vict2->va;
					nullVict = 1;
					break;
				}
				vict2 = LIST_NEXT(vict2);
			}
			if (!nullVict)
			{

				struct victem *vict3 = LIST_FIRST(&vicList);

				while (vict3 != NULL)
				{

					if (vict3->index > max)
					{
						max = vict3->index;
						victVa = vict3->va;
					}
					vict3 = LIST_NEXT(vict3);
				}
			}
			struct WorkingSetElement *dwse1 = LIST_FIRST(&dummyWs);
			while (dwse1 != NULL)
			{
				if (dwse1->virtual_address == victVa)
				{
					LIST_REMOVE(&(dummyWs), dwse1);
					kfree(dwse1);
					break;
				}
				dwse1 = LIST_NEXT(dwse1);
			}
			assert(refEle->virtual_address >= 0 && refEle->virtual_address < USER_TOP);
			struct WorkingSetElement *dwse3 = kmalloc(sizeof(struct WorkingSetElement));
			if (dwse3 == NULL)
			{
				panic("can't create a new WS element");
			}
			dwse3->virtual_address = ROUNDDOWN(refEle->virtual_address, PAGE_SIZE);
			dwse3->sweeps_counter = 0;
			dwse3->time_stamp = 0x00000000;
			LIST_INSERT_TAIL(&(dummyWs), dwse3);

			faultNum++;
			struct victem *vic_temp, *vic_temp2;
			for (vic_temp = LIST_FIRST(&vicList); vic_temp != NULL; vic_temp = vic_temp2)
			{
				vic_temp2 = LIST_NEXT(vic_temp);
				LIST_REMOVE(&(vicList), vic_temp);
				kfree(vic_temp);
			}
			int vsize = LIST_SIZE(&(vicList));
		}

		else if (dummyWs.size < maxWSSize)
		{
			assert(refEle->virtual_address >= 0 && refEle->virtual_address < USER_TOP);
			struct WorkingSetElement *dwse3 = kmalloc(sizeof(struct WorkingSetElement));
			if (dwse3 == NULL)
			{
				panic("can't create a new WS element");
			}
			dwse3->virtual_address = ROUNDDOWN(refEle->virtual_address, PAGE_SIZE);
			dwse3->sweeps_counter = 0;
			dwse3->time_stamp = 0x00000000;
			LIST_INSERT_TAIL(&(dummyWs), dwse3);
			faultNum++;
		}
	}
	return faultNum; // Comment the following line
// panic("get_optimal_num_faults() is not implemented yet...!!");
#else
	panic("not handled when KERN HEAP is disabled");
#endif
}

void page_fault_handler(struct Env *faulted_env, uint32 fault_va)
{
#if USE_KHEAP
	if (isPageReplacmentAlgorithmOPTIMAL())
	{
		fault_va = ROUNDDOWN(fault_va, PAGE_SIZE);
		if (faulted_env->optActiveList.size == 0)
		{
			struct WorkingSetElement *wse;
			LIST_FOREACH(wse, &(faulted_env->page_WS_list))
			{
				struct WorkingSetElement *newElement58 = env_page_ws_list_create_element(faulted_env, wse->virtual_address);
				if (newElement58 != NULL)
				{
					LIST_INSERT_TAIL(&(faulted_env->optActiveList), newElement58);
				}
			}
		}

		bool found = 0;
		struct WorkingSetElement *optE;
		LIST_FOREACH(optE, &(faulted_env->optActiveList))
		{
			if (optE->virtual_address == fault_va)
			{
				found = 1;
			}
		}

		int ret2 = alloc_page(faulted_env->env_page_directory, fault_va, PERM_PRESENT | PERM_USER | PERM_WRITEABLE, 0);
		if (ret2 == 0)
		{
			pf_read_env_page(faulted_env, (void *)fault_va);
		}
		else if (ret2 == 1)
		{
			pt_set_page_permissions(faulted_env->env_page_directory, fault_va, PERM_PRESENT, 0);
		}
		uint32 size58 = LIST_SIZE(&(faulted_env->optActiveList));
		if(!found){
		if (size58 == (faulted_env->page_WS_max_size))
		{ // sure this the correct way to compare the size
			struct WorkingSetElement *activeWS_elament58;
			LIST_FOREACH(activeWS_elament58, &(faulted_env->optActiveList))
			{
				uint32 va58 = ROUNDDOWN(activeWS_elament58->virtual_address, PAGE_SIZE);
				//  cprintf("%dva58\n",va58);
				pt_set_page_permissions(faulted_env->env_page_directory, va58, 0, PERM_PRESENT);
				LIST_REMOVE(&(faulted_env->optActiveList), activeWS_elament58);
			}
		}
		struct WorkingSetElement *faulted_page58 = env_page_ws_list_create_element(faulted_env, fault_va);
		LIST_INSERT_TAIL(&(faulted_env->optActiveList), faulted_page58);
		struct PageRefElement *refElement58 = kmalloc(sizeof(struct PageRefElement));
		uint32 rva = ROUNDDOWN(faulted_page58->virtual_address, PAGE_SIZE);
		refElement58->virtual_address = rva;
		LIST_INSERT_TAIL(&(faulted_env->referenceStreamList), refElement58);
		// TODO: [PROJECT'25.IM#1] FAULT HANDLER II - #1 Optimal Reference Stream
		// Your code is here
		// Comment the following line
		// panic("page_fault_handler().REPLACEMENT is not implemented yet...!!");
	}
	}
	else
	{

		struct WorkingSetElement *victimWSElement = NULL;
		uint32 wsSize = LIST_SIZE(&(faulted_env->page_WS_list));

		if (wsSize < (faulted_env->page_WS_max_size))
		{
			// TODO: [PROJECT'25.GM#3] FAULT HANDLER I - #3 placement
			// Your code is here
			// Comment the following line
			// panic("page_fault_handler().PLACEMENT is not implemented yet...!!");
			struct FrameInfo *frame_info = NULL;

			struct WorkingSetElement *wse;
			allocate_frame(&frame_info);
			map_frame(faulted_env->env_page_directory, frame_info, fault_va, PERM_PRESENT | PERM_USER | PERM_WRITEABLE);
			uint32 ret = pf_read_env_page(faulted_env, (void *)fault_va);
			if (ret == E_PAGE_NOT_EXIST_IN_PF)
			{
				if ((fault_va >= USER_HEAP_START && fault_va < USER_HEAP_MAX) || (fault_va >= USTACKBOTTOM && fault_va < USTACKTOP))
				{
					if (fault_va == USTACKBOTTOM)
					{
						panic("this is the gaurd page cant allocate frame \n");
					}

					wse = env_page_ws_list_create_element(faulted_env, fault_va);

					if (faulted_env->page_last_WS_element != NULL)
						LIST_INSERT_BEFORE(&faulted_env->page_WS_list, faulted_env->page_last_WS_element, wse);
					else
						LIST_INSERT_TAIL(&faulted_env->page_WS_list, wse);
				}
				else
				{
					unmap_frame(faulted_env->env_page_directory, fault_va);
					free_frame(frame_info);
					env_exit();
				}
			}
			else if (ret == 0)
			{
				wse = env_page_ws_list_create_element(faulted_env, fault_va);
				if (faulted_env->page_last_WS_element != NULL)
					LIST_INSERT_BEFORE(&faulted_env->page_WS_list, faulted_env->page_last_WS_element, wse);
				else
					LIST_INSERT_TAIL(&faulted_env->page_WS_list, wse);
			}
			else
			{
				if (faulted_env->page_last_WS_element == NULL)

					faulted_env->page_last_WS_element = NULL;
			}
			int newwssize = LIST_SIZE(&faulted_env->page_WS_list);
			if (newwssize == (faulted_env->page_WS_max_size) && (faulted_env->page_last_WS_element == NULL))
			{
				faulted_env->page_last_WS_element = faulted_env->page_WS_list.lh_first;
			}
		}

		else if (isPageReplacmentAlgorithmCLOCK())
		{
			unsigned int victmVa;
			while (1 == 1)
			{
				int perm58 = pt_get_page_permissions(faulted_env->env_page_directory, faulted_env->page_last_WS_element->virtual_address);
				if ((perm58 & PERM_USED) == 0)
				{
					victmVa = faulted_env->page_last_WS_element->virtual_address;
					struct WorkingSetElement *wseL1 = LIST_LAST(&(faulted_env->page_WS_list));
					if (faulted_env->page_last_WS_element == wseL1)
					{
						struct WorkingSetElement *wseF = LIST_FIRST(&(faulted_env->page_WS_list));
						faulted_env->page_last_WS_element = wseF; // åá åÏÇ íÌÚáäí ÇÔíÑ Çáí Çá first WS
						break;
					}
					else
					{
						struct WorkingSetElement *next1 = LIST_NEXT(faulted_env->page_last_WS_element);
						faulted_env->page_last_WS_element = next1;
						break;
					}
				}
				else if ((perm58 & PERM_USED) == PERM_USED)
				{
					pt_set_page_permissions(faulted_env->env_page_directory, faulted_env->page_last_WS_element->virtual_address, 0, PERM_USED);
					struct WorkingSetElement *wseL = LIST_LAST(&(faulted_env->page_WS_list));
					if (faulted_env->page_last_WS_element == wseL)
					{
						struct WorkingSetElement *wseF = LIST_FIRST(&(faulted_env->page_WS_list));
						faulted_env->page_last_WS_element = wseF; // åá åÏÇ íÌÚáäí ÇÔíÑ Çáí Çá first WS
					}
					else
					{
						struct WorkingSetElement *next = LIST_NEXT(faulted_env->page_last_WS_element);
						faulted_env->page_last_WS_element = next;
					}
				}
			}

			int modPerm = pt_get_page_permissions(faulted_env->env_page_directory, victmVa);
			if ((modPerm & PERM_MODIFIED) == PERM_MODIFIED)
			{
				uint32 *page_table = NULL;
				get_page_table(faulted_env->env_page_directory, victmVa, &page_table);
				struct FrameInfo *frame_info = get_frame_info(faulted_env->env_page_directory, victmVa, &page_table);
				pf_update_env_page(faulted_env, victmVa, frame_info);
			}

			env_page_ws_invalidate(faulted_env, victmVa);

			struct FrameInfo *frameInfo58 = NULL;
			allocate_frame(&frameInfo58);
			map_frame(faulted_env->env_page_directory, frameInfo58, fault_va, PERM_PRESENT | PERM_USER | PERM_WRITEABLE);
			int pRet = pf_read_env_page(faulted_env, (void *)fault_va);
			bool inHeapStack = 0;

			if ((fault_va < USER_HEAP_MAX && fault_va >= USER_HEAP_START) || (fault_va < USTACKTOP && fault_va >= USTACKBOTTOM))
			{
				inHeapStack = 1;
			}
			if (pRet == E_PAGE_NOT_EXIST_IN_PF && inHeapStack == 0)
			{
				unmap_frame(faulted_env->env_page_directory, fault_va);
				free_frame(frameInfo58);
				env_exit();
			}
			else
			{
				struct WorkingSetElement *Fwse = env_page_ws_list_create_element(faulted_env, fault_va);
				struct WorkingSetElement *first = LIST_FIRST(&(faulted_env->page_WS_list));
				if (faulted_env->page_last_WS_element == first)
				{
					LIST_INSERT_TAIL(&(faulted_env->page_WS_list), Fwse);
				}
				else
				{
					LIST_INSERT_BEFORE(&(faulted_env->page_WS_list), faulted_env->page_last_WS_element, Fwse);
				}
			}
		}
		else if (isPageReplacmentAlgorithmLRU(PG_REP_LRU_TIME_APPROX))
		{
			// TODO: [PROJECT'25.IM#6] FAULT HANDLER II - #2 LRU Aging Replacement
			// Your code is here
			// Comment the following line
			//  panic("page_fault_handler().REPLACEMENT is not implemented yet...!!");

			struct WorkingSetElement *currentWS;
			unsigned int lowestTimestamp = LIST_FIRST(&faulted_env->page_WS_list)->time_stamp;
			victimWSElement = LIST_FIRST(&faulted_env->page_WS_list);

			LIST_FOREACH(currentWS, &faulted_env->page_WS_list)
			{
				if (currentWS->time_stamp < lowestTimestamp)
				{
					lowestTimestamp = currentWS->time_stamp;
					victimWSElement = currentWS;
				}
			}

			int prems = pt_get_page_permissions(faulted_env->env_page_directory, victimWSElement->virtual_address);

			if (prems & PERM_MODIFIED)
			{
				uint32 *page_table;
				int ret = get_page_table(faulted_env->env_page_directory, victimWSElement->virtual_address, &page_table);
				struct FrameInfo *frameinfo = get_frame_info(faulted_env->env_page_directory, victimWSElement->virtual_address, &page_table);
				pf_update_env_page(faulted_env, victimWSElement->virtual_address, frameinfo);
			}
			env_page_ws_invalidate(faulted_env, victimWSElement->virtual_address);

			struct FrameInfo *frame_info = NULL;

			allocate_frame(&frame_info);

			map_frame(faulted_env->env_page_directory, frame_info, fault_va, PERM_PRESENT | PERM_USER | PERM_WRITEABLE);

			uint32 rwse = pf_read_env_page(faulted_env, (void *)fault_va);

			bool stackAddresss = (fault_va >= USER_HEAP_START && fault_va < USER_HEAP_MAX) || (fault_va >= USTACKBOTTOM && fault_va < USTACKTOP);
			bool foundVA = rwse == 0;

			if (foundVA == 0 && stackAddresss == 0)
			{
//				unmap_frame(faulted_env->env_page_directory, fault_va);
//				free_frame(frame_info);
				env_exit();
			}


			struct WorkingSetElement *wse = env_page_ws_list_create_element(faulted_env, fault_va);
			LIST_INSERT_TAIL(&faulted_env->page_WS_list, wse);

		}
		else if (isPageReplacmentAlgorithmModifiedCLOCK())
		{
			// TODO: [PROJECT'25.IM#6] FAULT HANDLER II - #3 Modified Clock Replacement
			// Your code is here
			// Comment the following line
			//  panic("page_fault_handler().REPLACEMENT is not implemented yet...!!");

			int size = LIST_SIZE(&faulted_env->page_WS_list);
			for (int i = 0; i < 2; i++)
			{

				struct WorkingSetElement *currentws = faulted_env->page_last_WS_element;
				// trial 1
				for (int j = 0; j < size; j++)
				{

					uint32 perms = pt_get_page_permissions(faulted_env->env_page_directory, currentws->virtual_address);
					bool isModified = ((perms & PERM_MODIFIED) ? 1 : 0);
					bool isUsed = ((perms & PERM_USED) ? 1 : 0);
					if (isUsed == 0 && isModified == 0)
					{
						victimWSElement = currentws;
						break;
					}
					struct WorkingSetElement *nextws = LIST_NEXT(currentws);
					if (nextws == NULL)
						nextws = LIST_FIRST(&faulted_env->page_WS_list);

					currentws = nextws;
				}

				if (victimWSElement != NULL)
					break;

				// trial 2
				currentws = faulted_env->page_last_WS_element;
				for (int j = 0; j < size; j++)
				{

					uint32 perms = pt_get_page_permissions(faulted_env->env_page_directory, currentws->virtual_address);
					bool isUsed = ((perms & PERM_USED) ? 1 : 0);
					if (isUsed == 0)
					{
						victimWSElement = currentws;
						break;
					}
					else
					{
						pt_set_page_permissions(faulted_env->env_page_directory, currentws->virtual_address, 0, PERM_USED);
					}
					struct WorkingSetElement *nextws = LIST_NEXT(currentws);
					if (nextws == NULL)
						nextws = LIST_FIRST(&faulted_env->page_WS_list);

					currentws = nextws;
				}

				if (victimWSElement != NULL)
					break;
			}

			struct WorkingSetElement *prevws = LIST_PREV(victimWSElement);
			// removing the victim
			int prems = pt_get_page_permissions(faulted_env->env_page_directory, victimWSElement->virtual_address);
			if (prems & PERM_MODIFIED)
			{
				uint32 *page_table;
				int ret = get_page_table(faulted_env->env_page_directory, victimWSElement->virtual_address, &page_table);
				struct FrameInfo *frameinfo = get_frame_info(faulted_env->env_page_directory, victimWSElement->virtual_address, &page_table);
				pf_update_env_page(faulted_env, victimWSElement->virtual_address, frameinfo);
			}
			env_page_ws_invalidate(faulted_env, victimWSElement->virtual_address);

			// placing the new page
			struct FrameInfo *frame_info = NULL;
			struct WorkingSetElement *wse = env_page_ws_list_create_element(faulted_env, fault_va);
			allocate_frame(&frame_info);

			map_frame(faulted_env->env_page_directory, frame_info, fault_va, PERM_PRESENT | PERM_USER | PERM_WRITEABLE);

			uint32 rwse = pf_read_env_page(faulted_env, (void *)fault_va);

			bool stackAddresss = (fault_va >= USER_HEAP_START && fault_va < USER_HEAP_MAX) || (fault_va >= USTACKBOTTOM && fault_va < USTACKTOP);
			bool foundVA = rwse == 0;

			if (foundVA == 0 && stackAddresss == 0)
			{
				unmap_frame(faulted_env->env_page_directory, fault_va);
				free_frame(frame_info);
				env_exit();
			}

			else
			{
				if (prevws == NULL)
					LIST_INSERT_HEAD(&faulted_env->page_WS_list, wse);
				else
					LIST_INSERT_AFTER(&faulted_env->page_WS_list, prevws, wse);

				struct WorkingSetElement *nextws = LIST_NEXT(wse);
				if (nextws == NULL)
					faulted_env->page_last_WS_element = LIST_FIRST(&faulted_env->page_WS_list);
				else
					faulted_env->page_last_WS_element = nextws;
			}
			// cprintf("the print of ws list at end of the function\n\n");
			// env_page_ws_print(faulted_env);
		}
	}
	#endif
}

void __page_fault_handler_with_buffering(struct Env *curenv, uint32 fault_va)
{
	// #if USE_KHEAP
	panic("this function is not required...!!");
	// #endif
}
