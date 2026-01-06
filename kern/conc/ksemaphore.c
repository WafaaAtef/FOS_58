// Kernel-level Semaphore
#include <kern/cpu/sched.h>
#include "inc/types.h"
#include "inc/x86.h"
#include "inc/memlayout.h"
#include "inc/mmu.h"
#include "inc/environment_definitions.h"
#include "inc/assert.h"
#include "inc/string.h"
#include "ksemaphore.h"
#include "channel.h"
#include "../cpu/cpu.h"
#include "../proc/user_environment.h"

void init_ksemaphore(struct ksemaphore *ksem, int value, char *name)
{
	init_channel(&(ksem->chan), "ksemaphore channel");
	init_kspinlock(&(ksem->lk), "lock of ksemaphore");
	strcpy(ksem->name, name);
	ksem->count = value;
}

void wait_ksemaphore(struct ksemaphore *ksem)
{
	acquire_kspinlock(&ksem->lk);
	ksem->count--;
	if (ksem->count < 0)
	{
		sleep(&ksem->chan, &ksem->lk);
	}
	release_kspinlock(&ksem->lk);
}
// TODO: [PROJECT'25.IM#5] KERNEL PROTECTION: #6 SEMAPHORE - wait_ksemaphore
// Your code is here
// Comment the following linem
// panic("wait_ksemaphore() is not implemented yet...!!");

void signal_ksemaphore(struct ksemaphore *ksem)
{
	acquire_kspinlock(&ksem->lk);
	ksem->count++;
	if (ksem->count <= 0)
	{
		acquire_kspinlock(&ProcessQueues.qlock);
		struct Env *ProcessNasha = LIST_FIRST(&ksem->chan.queue);
		remove_from_queue(&ksem->chan.queue, ProcessNasha);
		sched_insert_ready(ProcessNasha);
		release_kspinlock(&ProcessQueues.qlock);
	}
	release_kspinlock(&ksem->lk);
}

// TODO: [PROJECT'25.IM#5] KERNEL PROTECTION: #7 SEMAPHORE - signal_ksemaphore
// Your code is here
// Comment the following line
// panic("signal_ksemaphore() is not implemented yet...!!");
