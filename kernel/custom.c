#include "types.h"
#include "riscv.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"
#include "proc.h"
#include "syscall.h"
#include "defs.h"

#define MLFQ_PRIORITY_BOOST_TICKS 128

extern struct spinlock wait_lock;
extern struct proc proc[];
extern uint ticks;

int mlfq_last_boost_ticks;

// ticks per MLFQ level (level 0 = highest priority)
int mlfq_ticks[] = {
  [0] 2,
  [1] 4,
  [2] 8,
  [3] 16
};

// PA1

uint64
sys_hello(void)
{
  printf("Hello from the kernel!\n");
  return 0;
}

uint64
sys_getpid2(void)
{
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

// PA2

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

// PA3

#define NFRAMES         ((128*1024*1024) / PGSIZE)
#define NSWAP_SLOTS     512
#define MAX_USER_FRAMES 128

// PA4

#define NRAID_DISKS     4
#define PAGES_PER_DISK  512
#define ROTATIONAL_C    5
#define DISK_SCHED_FCFS 0
#define DISK_SCHED_SSTF 1
#define RAID_MODE_0     0
#define RAID_MODE_1     1
#define RAID_MODE_5     2
#define DISK_QUEUE_MAX  64

// disk layout: swap region starts at block FSSIZE on the virtio disk
// each virtual disk d occupies DISK_REGION_SIZE contiguous blocks
#define BLOCKS_PER_PAGE  (PGSIZE / BSIZE)
#define DISK_REGION_SIZE (PAGES_PER_DISK * BLOCKS_PER_PAGE)
#define SWAP_START_BLOCK FSSIZE

struct frame_entry {
  struct proc *owner;
  uint64       va;
  int          ref_bit;
};

static struct frame_entry frame_table[NFRAMES];
static struct spinlock     frametable_lock;
static int                 clock_hand;
static int                 current_user_frames;

static int             swap_used[NSWAP_SLOTS];
static struct spinlock swap_lock;

struct disk_req {
  int      valid;
  int      disk_id;
  int      block;
  int      is_write;
  void    *buf;
  int      priority;  // mlfq_lvl of requester (0 = highest)
  uint64   seq;
  int      latency;
};

static struct disk_req  disk_queue[DISK_QUEUE_MAX];
static int              disk_sched_policy;
static int              raid_mode;
static int              disk_head[NRAID_DISKS];
static struct spinlock  disk_sched_lock;
static uint64           g_req_seq;

static uint64           g_disk_reads;
static uint64           g_disk_writes;
static uint64           g_disk_total_latency;
static uint64           g_disk_ops;
static struct spinlock  diskstats_lock;

void
frametable_init(void)
{
  initlock(&frametable_lock, "frametable");
  initlock(&swap_lock, "swap");
  initlock(&disk_sched_lock, "disksched");
  initlock(&diskstats_lock, "diskstats");
  clock_hand = 0;
  current_user_frames = 0;
  disk_sched_policy = DISK_SCHED_FCFS;
  raid_mode = RAID_MODE_0;
  for (int i = 0; i < NRAID_DISKS; i++) disk_head[i] = 0;
  g_disk_reads = g_disk_writes = g_disk_total_latency = g_disk_ops = g_req_seq = 0;
  for (int i = 0; i < DISK_QUEUE_MAX; i++) disk_queue[i].valid = 0;
}

// disk_exec: perform the actual virtio I/O for a request.
// must be called with no spinlocks held since bread/bwrite sleep.
static void
disk_exec(struct disk_req *req)
{
  int dev  = ROOTDEV;
  int base = SWAP_START_BLOCK
           + req->disk_id * DISK_REGION_SIZE
           + req->block   * BLOCKS_PER_PAGE;

  if (req->is_write) {
    for (int i = 0; i < BLOCKS_PER_PAGE; i++) {
      // use bget instead of bread to skip reading old data we're about to overwrite
      struct buf *b = bget(dev, base + i);
      b->valid = 1;
      memmove(b->data, (char *)req->buf + i * BSIZE, BSIZE);
      bwrite(b);
      brelse(b);
    }
  } else {
    for (int i = 0; i < BLOCKS_PER_PAGE; i++) {
      struct buf *b = bread(dev, base + i);
      memmove((char *)req->buf + i * BSIZE, b->data, BSIZE);
      brelse(b);
    }
  }

  acquire(&diskstats_lock);
  if (req->is_write) g_disk_writes++; else g_disk_reads++;
  g_disk_total_latency += (uint64)req->latency;
  g_disk_ops++;
  release(&diskstats_lock);
}

// direct read bypassing the scheduler queue, used for RAID 5 parity RMW
static void
disk_direct_read(int disk_id, int block, void *dst)
{
  int dev  = ROOTDEV;
  int base = SWAP_START_BLOCK + disk_id * DISK_REGION_SIZE + block * BLOCKS_PER_PAGE;
  for (int i = 0; i < BLOCKS_PER_PAGE; i++) {
    struct buf *b = bread(dev, base + i);
    memmove((char *)dst + i * BSIZE, b->data, BSIZE);
    brelse(b);
  }
  acquire(&diskstats_lock);
  g_disk_reads++;
  g_disk_ops++;
  release(&diskstats_lock);
}

// select the next request to service for disk_id under the current policy
static int
disk_pick_next(int disk_id)
{
  int    best      = -1;
  int    best_dist = 0x7fffffff;
  uint64 best_seq  = (uint64)-1;
  int    best_pri  = 4;

  for (int i = 0; i < DISK_QUEUE_MAX; i++) {
    struct disk_req *r = &disk_queue[i];
    if (!r->valid || r->disk_id != disk_id) continue;

    if (disk_sched_policy == DISK_SCHED_FCFS) {
      if (r->priority < best_pri ||
          (r->priority == best_pri && r->seq < best_seq)) {
        best = i; best_seq = r->seq; best_pri = r->priority;
      }
    } else { // SSTF: prefer closer blocks, break ties by priority then arrival
      int dist = disk_head[disk_id] - r->block;
      if (dist < 0) dist = -dist;
      if (r->priority < best_pri ||
          (r->priority == best_pri && dist < best_dist) ||
          (r->priority == best_pri && dist == best_dist && r->seq < best_seq)) {
        best = i; best_dist = dist; best_pri = r->priority; best_seq = r->seq;
      }
    }
  }
  return best;
}

// enqueue a request, pick the best one under the scheduling policy, then execute it.
// lock is released before calling disk_exec since I/O sleeps.
static void
disk_enqueue_exec(int disk_id, int block, int is_write, void *buf, int priority)
{
  struct disk_req req_copy;
  int             have_req = 0;

  acquire(&disk_sched_lock);

  int slot = -1;
  for (int i = 0; i < DISK_QUEUE_MAX; i++)
    if (!disk_queue[i].valid) { slot = i; break; }

  if (slot < 0) {
    // queue full — run this request directly
    int lat = disk_head[disk_id] - block;
    if (lat < 0) lat = -lat;
    lat += ROTATIONAL_C;
    disk_head[disk_id] = block;
    req_copy = (struct disk_req){
      .valid = 1, .disk_id = disk_id, .block = block,
      .is_write = is_write, .buf = buf,
      .priority = priority, .seq = g_req_seq++, .latency = lat,
    };
    have_req = 1;
    release(&disk_sched_lock);
    disk_exec(&req_copy);
    return;
  }

  disk_queue[slot] = (struct disk_req){
    .valid = 1, .disk_id = disk_id, .block = block,
    .is_write = is_write, .buf = buf,
    .priority = priority, .seq = g_req_seq++, .latency = 0,
  };

  int next = disk_pick_next(disk_id);
  if (next >= 0) {
    int lat = disk_head[disk_queue[next].disk_id] - disk_queue[next].block;
    if (lat < 0) lat = -lat;
    lat += ROTATIONAL_C;
    disk_head[disk_queue[next].disk_id] = disk_queue[next].block;
    req_copy         = disk_queue[next];
    req_copy.latency = lat;
    disk_queue[next].valid = 0;
    have_req = 1;
  }

  release(&disk_sched_lock);

  if (have_req)
    disk_exec(&req_copy);
}

static void
swap_write_page(int logical_slot, void *src)
{
  int pri = myproc() ? myproc()->mlfq_lvl : 3;

  acquire(&disk_sched_lock);
  int mode = raid_mode;
  release(&disk_sched_lock);

  switch (mode) {
    case RAID_MODE_0:
    default: {
      int d = logical_slot % NRAID_DISKS;
      int b = logical_slot / NRAID_DISKS;
      disk_enqueue_exec(d, b, 1, src, pri);
      break;
    }
    case RAID_MODE_1: {
      // mirror: write to two disks
      int d1 = logical_slot % 2;
      int d2 = d1 + 2;
      int b  = logical_slot / 2;
      disk_enqueue_exec(d1, b, 1, src, pri);
      disk_enqueue_exec(d2, b, 1, src, pri);
      break;
    }
    case RAID_MODE_5: {
      int sr  = logical_slot / (NRAID_DISKS - 1);
      int dof = logical_slot % (NRAID_DISKS - 1);
      int pd  = sr % NRAID_DISKS;          // parity disk for this stripe
      int dd  = dof >= pd ? dof + 1 : dof; // data disk (skip parity disk)

      // parity RMW: read old data and old parity, compute new parity, write both
      char *old_data   = kalloc();
      char *new_parity = kalloc();
      if (!old_data || !new_parity) {
        if (old_data)   kfree(old_data);
        if (new_parity) kfree(new_parity);
        disk_enqueue_exec(dd, sr, 1, src, pri);
        break;
      }

      disk_direct_read(dd, sr, old_data);
      disk_direct_read(pd, sr, new_parity);

      for (int i = 0; i < PGSIZE; i++)
        new_parity[i] = new_parity[i] ^ old_data[i] ^ ((char *)src)[i];
      kfree(old_data);

      disk_enqueue_exec(dd, sr, 1, src,        pri);
      disk_enqueue_exec(pd, sr, 1, new_parity, pri);
      kfree(new_parity);
      break;
    }
  }
}

static void
swap_read_page(int logical_slot, void *dst)
{
  int pri = myproc() ? myproc()->mlfq_lvl : 3;

  acquire(&disk_sched_lock);
  int mode = raid_mode;
  release(&disk_sched_lock);

  switch (mode) {
    case RAID_MODE_0:
    default: {
      int d = logical_slot % NRAID_DISKS;
      int b = logical_slot / NRAID_DISKS;
      disk_enqueue_exec(d, b, 0, dst, pri);
      break;
    }
    case RAID_MODE_1: {
      // read from first mirror
      int d1 = logical_slot % 2;
      int b  = logical_slot / 2;
      disk_enqueue_exec(d1, b, 0, dst, pri);
      break;
    }
    case RAID_MODE_5: {
      int sr  = logical_slot / (NRAID_DISKS - 1);
      int dof = logical_slot % (NRAID_DISKS - 1);
      int pd  = sr % NRAID_DISKS;
      int dd  = dof >= pd ? dof + 1 : dof;
      disk_enqueue_exec(dd, sr, 0, dst, pri);
      break;
    }
  }
}

static int
frame_idx(uint64 pa)
{
  return (int)((pa - KERNBASE) / PGSIZE);
}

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

int
pa3_frame_limit_reached(void)
{
  acquire(&frametable_lock);
  int reached = (current_user_frames >= MAX_USER_FRAMES);
  release(&frametable_lock);
  return reached;
}

int
pa3_free_swap_slot(int slot)
{
  if (slot < 0 || slot >= NSWAP_SLOTS) return -1;
  acquire(&swap_lock);
  swap_used[slot] = 0;
  release(&swap_lock);
  return 0;
}

static int
find_free_swap_slot(void)
{
  for (int i = 0; i < NSWAP_SLOTS; i++) {
    if (!swap_used[i])
      return i;
  }
  return -1;
}

// clock-inspired victim selection: evict from lowest MLFQ priority first,
// giving second chance to recently-used pages (ref_bit)
static int
clock_find_victim(void)
{
  for (int lvl = 3; lvl >= 0; lvl--) {
    for (int i = 0; i < NFRAMES; i++) {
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

  acquire(&swap_lock);
  int slot = find_free_swap_slot();
  if (slot < 0) {
    release(&swap_lock);
    release(&frametable_lock);
    return 0;
  }
  swap_used[slot] = 1;
  release(&swap_lock);

  // mark the victim's PTE as swapped: store slot in bits[18:10], clear PTE_V
  pte_t *pte = walk(victim_proc->pagetable, victim_va, 0);
  if (pte != 0) {
    uint64 orig_flags = PTE_FLAGS(*pte) & ~PTE_V;
    *pte = ((uint64)slot << 10) | orig_flags | PTE_SWAPPED;
  }
  sfence_vma();

  victim_proc->pages_evicted++;
  victim_proc->pages_swapped_out++;
  if (victim_proc->resident_pages > 0)
    victim_proc->resident_pages--;

  frame_table[victim_idx].owner   = 0;
  frame_table[victim_idx].va      = 0;
  frame_table[victim_idx].ref_bit = 0;
  if (current_user_frames > 0)
    current_user_frames--;

  release(&frametable_lock);

  swap_write_page(slot, (void *)victim_pa);

  return victim_pa;
}

uint64
pa3_swapin(struct proc *p, pagetable_t pagetable, uint64 va, pte_t *pte)
{
  int    slot       = (int)(*pte >> 10);
  uint64 orig_flags = (*pte & 0x3FF & ~PTE_SWAPPED) | PTE_V;
  if (slot < 0 || slot >= NSWAP_SLOTS || !swap_used[slot])
    return 0;

  uint64 mem;
  if (pa3_frame_limit_reached()) {
    mem = pa3_evict_and_alloc(p, va);
    if (mem == 0)
      mem = (uint64)kalloc();
  } else {
    mem = (uint64)kalloc();
    if (mem == 0)
      mem = pa3_evict_and_alloc(p, va);
  }
  if (mem == 0)
    return 0;

  swap_read_page(slot, (void *)mem);

  acquire(&swap_lock);
  swap_used[slot] = 0;
  release(&swap_lock);

  *pte = PA2PTE(mem) | orig_flags;
  sfence_vma();

  frametable_register(mem, p, va);

  p->pages_swapped_in++;
  p->page_faults++;

  return mem;
}

uint64
sys_setdisksched(void)
{
  int policy;
  argint(0, &policy);
  if (policy != DISK_SCHED_FCFS && policy != DISK_SCHED_SSTF)
    return -1;
  acquire(&disk_sched_lock);
  disk_sched_policy = policy;
  release(&disk_sched_lock);
  return 0;
}

uint64
sys_setraidmode(void)
{
  int mode;
  argint(0, &mode);
  if (mode < RAID_MODE_0 || mode > RAID_MODE_5)
    return -1;
  acquire(&disk_sched_lock);
  acquire(&swap_lock);
  memset(swap_used, 0, sizeof(swap_used));
  release(&swap_lock);
  raid_mode = mode;
  release(&disk_sched_lock);
  return 0;
}

uint64
sys_getdiskstats(void)
{
  uint64 addrval;
  argaddr(0, &addrval);

  struct diskstats info;

  acquire(&diskstats_lock);
  info.disk_reads       = g_disk_reads;
  info.disk_writes      = g_disk_writes;
  info.avg_disk_latency = g_disk_ops ? g_disk_total_latency / g_disk_ops : 0;
  release(&diskstats_lock);

  acquire(&disk_sched_lock);
  info.sched_policy = disk_sched_policy;
  info.raid_mode    = raid_mode;
  for (int i = 0; i < NRAID_DISKS; i++)
    info.disk_head[i] = disk_head[i];
  release(&disk_sched_lock);

  return copyout(myproc()->pagetable, addrval, (char *)&info, sizeof(info));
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

// MLFQ Scheduler
// 4 priority levels (0 = highest). Rules:
//   - always run the highest-priority runnable process
//   - same priority: round-robin
//   - process exhausting its time slice gets demoted (unless interactive)
//   - priority boost every MLFQ_PRIORITY_BOOST_TICKS ticks
void
mlfq_scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();

  c->proc = 0;
  int curr_lvl = 0;
  struct proc *last_p = &proc[NPROC];

  if (cpuid() == 0)
    mlfq_last_boost_ticks = ticks;

  while (1) {
    intr_on();
    intr_off();

    for (p = proc; p < &proc[NPROC]; p++) {

      // CPU 0 handles periodic priority boost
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

        // demote if time slice exhausted and not interactive (few syscalls relative to ticks used)
        if (p->mlfq_lvl_ticks_left <= 0 && p->mlfq_lvl < 3 && delta_s < delta_ticks)
          p->mlfq_lvl++;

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
