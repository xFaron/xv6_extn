#include "types.h"
#include "riscv.h"
#include "param.h"
#include "memlayout.h"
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
  int ppid = p->parent ? p->parent->pid : 0;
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

// PA3 //

#define NFRAMES         ((128*1024*1024) / PGSIZE)  // 32768: one entry per physical frame
#define NSWAP_SLOTS     2048                         // 2048 pages (8MB) of in-memory swap space
#define MAX_USER_FRAMES 128                          // Max simultaneous user frames before eviction

struct frame_entry {
  struct proc *owner;   // NULL means free / not a tracked user frame
  uint64       va;      // Virtual address this frame backs in owner's pagetable
  int          ref_bit; // Reference bit for Clock algorithm
};

static struct frame_entry frame_table[NFRAMES];
static struct spinlock     frametable_lock;
static int                 clock_hand;
static int                 current_user_frames;    // How many user frames are in use

static char            swap_space[NSWAP_SLOTS][PGSIZE];
static int             swap_used[NSWAP_SLOTS];
static struct spinlock swap_lock;

void
frametable_init(void)
{
  initlock(&frametable_lock, "frametable");
  initlock(&swap_lock, "swap");
  clock_hand = 0;
  current_user_frames = 0;
}

// Returns the frame_table index for a given physical address.
static int
frame_idx(uint64 pa)
{
  return (int)((pa - KERNBASE) / PGSIZE);
}

// Register a user page in the frame table and increment resident_pages.
void
frametable_register(uint64 pa, struct proc *p, uint64 va)
{
  if (p == 0) return;
  int idx = frame_idx(pa);
  if (idx < 0 || idx >= NFRAMES) return;

  acquire(&frametable_lock);
  frame_table[idx].owner   = p;
  frame_table[idx].va      = va;
  frame_table[idx].ref_bit = 1;
  current_user_frames++;
  p->resident_pages++;
  release(&frametable_lock);
}

// Deregister a user page from the frame table and decrement resident_pages.
void
frametable_deregister(uint64 pa)
{
  int idx = frame_idx(pa);
  if (idx < 0 || idx >= NFRAMES) return;

  acquire(&frametable_lock);
  struct proc *owner = frame_table[idx].owner;
  if (owner != 0) {
    if (owner->resident_pages > 0)
      owner->resident_pages--;
    if (current_user_frames > 0)
      current_user_frames--;
    frame_table[idx].owner   = 0;
    frame_table[idx].va      = 0;
    frame_table[idx].ref_bit = 0;
  }
  release(&frametable_lock);
}

// Remove all frame table entries for a given process (safety cleanup on exit).
void
frametable_deregister_proc(struct proc *p)
{
  acquire(&frametable_lock);
  for (int i = 0; i < NFRAMES; i++) {
    if (frame_table[i].owner == p) {
      frame_table[i].owner   = 0;
      frame_table[i].va      = 0;
      frame_table[i].ref_bit = 0;
      if (current_user_frames > 0)
        current_user_frames--;
    }
  }
  release(&frametable_lock);
}

// Returns 1 if the user frame limit has been reached, 0 otherwise.
int
pa3_frame_limit_reached(void)
{
  acquire(&frametable_lock);
  int reached = (current_user_frames >= MAX_USER_FRAMES);
  release(&frametable_lock);
  return reached;
}

// Free a swap slot.
int
pa3_free_swap_slot(int slot)
{
  if (slot < 0 || slot >= NSWAP_SLOTS) return -1;
  acquire(&swap_lock);
  swap_used[slot] = 0;
  release(&swap_lock);
  return 0;
}

// Find a free swap slot. Caller must hold swap_lock.
static int
find_free_swap_slot(void)
{
  for (int i = 0; i < NSWAP_SLOTS; i++) {
    if (!swap_used[i])
      return i;
  }
  return -1;
}

// Clock page replacement algorithm.
static int
clock_find_victim(void)
{
  // Try each MLFQ level in order (0, 1, 2, 3).
  // For each level, do up to 2*NFRAMES clock steps (two sweeps):
  // first sweep clears ref_bits, second sweep evicts.
  for (int lvl = 0; lvl < 4; lvl++) {
    for (int iters = 0; iters < 2 * NFRAMES; iters++) {
      int i = clock_hand;
      clock_hand = (clock_hand + 1) % NFRAMES;

      if (frame_table[i].owner == 0 || frame_table[i].owner->mlfq_lvl != lvl)
        continue;

      if (frame_table[i].ref_bit == 1) {
        frame_table[i].ref_bit = 0;
        continue;
      }
      return i;
    }
  }

  return -1;
}

// Evict a victim page using Clock algorithm, write it to swap, and return the
// freed physical address to be reused for a new mapping.
// Returns 0 if no victim or no swap space is available.
uint64
pa3_evict_and_alloc(struct proc *requesting_proc, uint64 new_va)
{
  acquire(&frametable_lock);

  int victim_idx = clock_find_victim();
  if (victim_idx < 0) {
    release(&frametable_lock);
    return 0;
  }

  struct proc *victim_proc = frame_table[victim_idx].owner;
  uint64       victim_va   = frame_table[victim_idx].va;
  uint64       victim_pa   = KERNBASE + (uint64)victim_idx * PGSIZE;

  // Find a free swap slot
  acquire(&swap_lock);
  int slot = find_free_swap_slot();
  if (slot < 0) {
    release(&swap_lock);
    release(&frametable_lock);
    return 0;
  }
  swap_used[slot] = 1;
  release(&swap_lock);

  // Copy victim page contents to swap space
  memmove(swap_space[slot], (void *)victim_pa, PGSIZE);

  // Mark victim's PTE as swapped out.
  // Encoding: bits[18..10] = slot number, bits[9..0] = original flags (PTE_V cleared).
  // This preserves R/W/X/U so they can be restored exactly on swap-in.
  pte_t *pte = walk(victim_proc->pagetable, victim_va, 0);
  if (pte != 0) {
    uint64 orig_flags = PTE_FLAGS(*pte) & ~PTE_V;
    *pte = ((uint64)slot << 10) | orig_flags | PTE_SWAPPED;
  }
  sfence_vma(); // flush TLB so stale mapping is no longer used

  // Update victim process statistics
  victim_proc->pages_evicted++;
  victim_proc->pages_swapped_out++;
  if (victim_proc->resident_pages > 0)
    victim_proc->resident_pages--;

  // Clear frame table entry; caller will re-register for the new owner
  frame_table[victim_idx].owner   = 0;
  frame_table[victim_idx].va      = 0;
  frame_table[victim_idx].ref_bit = 0;
  if (current_user_frames > 0)
    current_user_frames--;           // frame is now untracked; re-incremented in frametable_register

  release(&frametable_lock);

  return victim_pa;
}

// Swap a page back in from swap space.
// pte must point to the swapped-out PTE entry (PTE_V=0, PTE_SWAPPED=1).
// Returns physical address on success, 0 on failure.
uint64
pa3_swapin(struct proc *p, pagetable_t pagetable, uint64 va, pte_t *pte)
{
  // Decode slot (bits[18..10]) and original flags (bits[9..0]) from the swapped-out PTE.
  int    slot       = (int)(*pte >> 10);  // orig_flags in bits[9..0] shift away completely
  uint64 orig_flags = (*pte & 0x3FF & ~PTE_SWAPPED) | PTE_V;
  if (slot < 0 || slot >= NSWAP_SLOTS || !swap_used[slot])
    return 0;

  // Allocate a new physical frame (evict if user frame limit reached or memory full)
  uint64 mem;
  if (pa3_frame_limit_reached()) {
    mem = pa3_evict_and_alloc(p, va);
    if (mem == 0)
      mem = (uint64)kalloc();  // swap full: exceed limit rather than crash
  } else {
    mem = (uint64)kalloc();
    if (mem == 0)
      mem = pa3_evict_and_alloc(p, va);
  }
  if (mem == 0)
    return 0;

  // Restore page contents from swap
  memmove((void *)mem, swap_space[slot], PGSIZE);

  // Free the swap slot
  acquire(&swap_lock);
  swap_used[slot] = 0;
  release(&swap_lock);

  // Update PTE to point to the new frame, restoring the exact original permissions
  // (e.g. text pages keep PTE_X and no PTE_W; data pages keep PTE_W and no PTE_X).
  *pte = PA2PTE(mem) | orig_flags;
  sfence_vma();

  // Register in frame table (also increments resident_pages)
  frametable_register(mem, p, va);

  // Update swap-in statistics
  p->pages_swapped_in++;
  p->page_faults++;

  return mem;
}

uint64
sys_getvmstats(void)
{
  struct proc *p;
  int argpid;
  uint64 addrval;
  argint(0, &argpid);
  argaddr(1, &addrval);

  struct vmstats info;

  for (p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if (p->pid == argpid && p->state != UNUSED) {
      info.page_faults       = p->page_faults;
      info.pages_evicted     = p->pages_evicted;
      info.pages_swapped_in  = p->pages_swapped_in;
      info.pages_swapped_out = p->pages_swapped_out;
      info.resident_pages    = p->resident_pages;

      copyout(myproc()->pagetable, addrval, (char *)&info, sizeof(info));
      release(&p->lock);
      return 0;
    }
    release(&p->lock);
  }

  return -1;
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