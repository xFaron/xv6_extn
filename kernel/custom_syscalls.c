#include "types.h"
#include "riscv.h"
#include "param.h"
#include "spinlock.h"
#include "proc.h"
#include "syscall.h"
#include "defs.h"

extern struct spinlock wait_lock;
extern struct proc proc[];

uint64
sys_hello(void) 
{
  printf("Hello from the kernel!\n");
  return 0;
}

uint64
sys_getpid2(void)
{
  // We don't require locks here, since, we are accessing data of our own process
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
  // The case here is similar to access the pid of the current process. No locks required!
  return myproc()->syscall_count;
}

uint64
sys_getchildsyscount(void)
{
  // We require locks here
  struct proc *p;
  int pid = myproc()->pid;

  int argpid;
  argint(0, &argpid);

  int syscall_count = 0;
  int found_child = 0;
  acquire(&wait_lock);
  for (p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    // Should be a Alive/Dead process with child_pid, whose parent's pid is also the myproc()->pid
    if (p->state != UNUSED && p->pid == argpid && p->parent && p->parent->pid == pid) {
      syscall_count += p->syscall_count;
      found_child = 1;
    }
    release(&p->lock);
  }
  release(&wait_lock);

  return found_child ? syscall_count : -1;

}
