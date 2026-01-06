/*
 * channel.c
 *
 *  Created on: Sep 22, 2024
 *      Author: HP
 */
#include "channel.h"
#include <kern/proc/user_environment.h>
#include <kern/cpu/sched.h>
#include <inc/string.h>
#include <inc/disk.h>

//===============================
// 1) INITIALIZE THE CHANNEL:
//===============================
// initialize its lock & queue
void init_channel(struct Channel *chan, char *name)
{
	strcpy(chan->name, name);
	init_queue(&(chan->queue));
}

//===============================
// 2) SLEEP ON A GIVEN CHANNEL:
//===============================
// Atomically release lock and sleep on chan.
// Reacquires lock when awakened.
// Ref: xv6-x86 OS code

void sleep(struct Channel *chan, struct kspinlock *lk)
{
	acquire_kspinlock(&ProcessQueues.qlock);
	struct Env *RoohNam = get_cpu_proc();
	enqueue(&chan->queue, RoohNam);
	RoohNam->env_status = ENV_BLOCKED;
	release_kspinlock(lk);
	sched();
	release_kspinlock(&ProcessQueues.qlock);
	acquire_kspinlock(lk);
}

//==================================================
// 3) WAKEUP ONE BLOCKED PROCESS ON A GIVEN CHANNEL:
//==================================================
// Wake up ONE process sleeping on chan.
// The qlock must be held.
// Ref: xv6-x86 OS code
// chan MUST be of type "struct Env_Queue" to hold the blocked processes
void wakeup_one(struct Channel *chan)
{
	acquire_kspinlock(&(ProcessQueues.qlock));
	if (!LIST_EMPTY(&chan->queue))
	{
		struct Env *Efrag = LIST_FIRST(&chan->queue);
		remove_from_queue(&chan->queue, Efrag);
		sched_insert_ready(Efrag);
	}
	release_kspinlock(&(ProcessQueues.qlock));
}

// TODO: [PROJECT'25.IM#5] KERNEL PROTECTION: #2 CHANNEL - wakeup_one
// Your code is here
// Comment the following line
// panic("wakeup_one() is not implemented yet...!!");

//====================================================
// 4) WAKEUP ALL BLOCKED PROCESSES ON A GIVEN CHANNEL:
//====================================================
// Wake up all processes sleeping on chan.
// The queues lock must be held.
// Ref: xv6-x86 OS code
// chan MUST be of type "struct Env_Queue" to hold the blocked processes

void wakeup_all(struct Channel *chan)
{
	acquire_kspinlock(&(ProcessQueues.qlock));
	while (!LIST_EMPTY(&chan->queue))
	{
		struct Env *MaHZOUZ = LIST_FIRST(&chan->queue);
		remove_from_queue(&chan->queue, MaHZOUZ);
		sched_insert_ready(MaHZOUZ);
	}
	release_kspinlock(&(ProcessQueues.qlock));
}
// TODO: [PROJECT'25.IM#5] KERNEL PROTECTION: #3 CHANNEL - wakeup_all
// Your code is here
// Comment the following line
//  //panic("wakeup_all() is not implemented yet...!!");
