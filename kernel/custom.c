#include "types.h"
#include "riscv.h"
#include "param.h"
#include "spinlock.h"
#include "proc.h"
#include "syscall.h"
#include "defs.h"

#define MLFQ_PRIORITY_BOOST_TICKS 128

extern struct spinlock wait_lock;
extern struct proc proc[];
extern uint ticks;

int mlfq_last_boost_ticks;

// Ticks per level
int mlfq_ticks[] = {
  [0] 2,  // Highest priority
  [1] 4,
  [2] 8,
  [3] 16  // Lowest priority
};

//                     //
// CUSTOM SYSTEM CALLS //
//                     //

// PA1 //

uint64
sys_hello(void) 
{
  printf("Hello from the kernel!\n");
  return 0;
}

uint64
sys_getpid2(void)
{
  // No locks required — accessing data of our own process
  return myproc()->pid;
}

uint64
sys_getppid(void)
{
  struct proc *p = myproc();
  acquire(&wait_lock);
  int ppid = p->parent ? p->parent->pid : 0;
  release(&wait_lock);
  return ppid;
}

uint64
sys_getnumchild(void)
{
  struct proc *p;
  int pid = myproc()->pid;
  int count = 0;

  acquire(&wait_lock);
  for (p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if (p->state != UNUSED && p->state != ZOMBIE && p->parent && p->parent->pid == pid)
      count++;
    release(&p->lock);
  }
  release(&wait_lock);

  return count;
}

uint64
sys_getsyscount(void)
{
  // Similar to pid access — no locks required
  return myproc()->syscall_count;
}

uint64
sys_getchildsyscount(void)
{
  struct proc *p;
  int pid = myproc()->pid;
  int argpid;
  argint(0, &argpid);

  int syscall_count = 0;
  int found_child = 0;

  acquire(&wait_lock);
  for (p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if (p->state != UNUSED && p->pid == argpid && p->parent && p->parent->pid == pid) {
      syscall_count += p->syscall_count;
      found_child = 1;
    }
    release(&p->lock);
  }
  release(&wait_lock);

  return found_child ? syscall_count : -1;
}

// PA2 //

uint64
sys_getlevel(void)
{
  return myproc()->mlfq_lvl;
}

uint64
sys_getmlfqinfo(void)
{
  struct proc *p;
  int argpid;
  uint64 addrval;
  argint(0, &argpid);
  argaddr(1, &addrval);

  struct mlfqinfo infoaddr;

  for (p = proc; p < &proc[NPROC]; p += 1) {
    acquire(&p->lock);
    if (p->pid == argpid && p->state != UNUSED && p->state != ZOMBIE) {
      infoaddr.level = p->mlfq_lvl;
      for (int i = 0; i < 4; i++)
        infoaddr.ticks[i] = p->mlfq_ticks_consumed[i];
      infoaddr.times_scheduled = p->mlfq_sched_count;
      infoaddr.total_syscalls = p->syscall_count;

      copyout(myproc()->pagetable, addrval, (char *)&infoaddr, sizeof(infoaddr));
      release(&p->lock);
      return 0;
    }
    release(&p->lock);
  }

  return 1;
}

//                   //
// SC-MLFQ Scheduler //
//                   //

// Scheduler
// There are 4 priority levels, 0 as the highest, till 3
// 1. Schedule highest priority first. Same priority scheduled via RR
// 2. Ticks are as 2, 4, 8, 16
// 3. Demotion rule applied. When run out of time slice, demote, unless interactive
// 4. Priority boost every MLFQ_PRIORITY_BOOST_TICKS global ticks
void
mlfq_scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();
  
  c->proc = 0;
  int curr_lvl = 0;
  struct proc *last_p = &proc[NPROC];
  
  if (cpuid() == 0) {
    mlfq_last_boost_ticks = ticks;
  }

  while (1) {
    intr_on();
    intr_off();

    for (p = proc; p < &proc[NPROC]; p++) {

      // Priority boost — handled by CPU0 only, using global ticks
      if (cpuid() == 0 && (ticks / MLFQ_PRIORITY_BOOST_TICKS) > (mlfq_last_boost_ticks / MLFQ_PRIORITY_BOOST_TICKS)) {
        for (struct proc *temp_p = proc; temp_p < &proc[NPROC]; temp_p++) {
          acquire(&temp_p->lock);
          if (temp_p->state == RUNNABLE)
            temp_p->mlfq_lvl = 0;
          release(&temp_p->lock);
        }
        mlfq_last_boost_ticks = ticks;
      }

      acquire(&p->lock);
      if (p->state == RUNNABLE && p->mlfq_lvl == curr_lvl) {

        int lvl_before_swtch = p->mlfq_lvl;

        p->state = RUNNING;
        p->mlfq_lvl_ticks_left = mlfq_ticks[lvl_before_swtch];
        c->proc = p;

        p->mlfq_sc_before_sched = p->syscall_count;
        p->mlfq_sched_count++;

        swtch(&c->context, &p->context);

        int delta_ticks = mlfq_ticks[lvl_before_swtch] - p->mlfq_lvl_ticks_left;
        int delta_s = p->syscall_count - p->mlfq_sc_before_sched;

        p->mlfq_ticks_consumed[lvl_before_swtch] += delta_ticks;

        // Demotion: if the process used up its full time slice, and not interactive usint deltaS < deltaTicks, demote it
        if (p->mlfq_lvl_ticks_left <= 0 && p->mlfq_lvl < 3 && delta_s < delta_ticks) {
          p->mlfq_lvl++;
        }

        c->proc = 0;
        curr_lvl = 0;
        last_p = p > proc ? p - 1 : &proc[NPROC];
      }
      release(&p->lock);

      if (p == last_p)
        curr_lvl++;

      if (curr_lvl == 4) {
        asm volatile("wfi");
        curr_lvl = 0;
      }
    }
  }
}