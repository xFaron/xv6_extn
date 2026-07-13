#ifndef XV6_TYPES
#define XV6_TYPES

typedef unsigned int   uint;
typedef unsigned short ushort;
typedef unsigned char  uchar;

typedef unsigned char uint8;
typedef unsigned short uint16;
typedef unsigned int  uint32;
typedef unsigned long uint64;

typedef uint64 pde_t;

// MLFQ info
struct mlfqinfo {
  int level;            // Current MLFQ level
  int ticks[4];         // Ticks consumed at each level
  int times_scheduled;  // Total number of times scheduled
  int total_syscalls;   // Total syscalls from getsyscount()
};

// VM stats (PA3)
struct vmstats {
  int page_faults;
  int pages_evicted;
  int pages_swapped_in;
  int pages_swapped_out;
  int resident_pages;
};

// Disk stats (PA4)
struct diskstats {
  uint64 disk_reads;
  uint64 disk_writes;
  uint64 avg_disk_latency;
  int    sched_policy;
  int    raid_mode;
  int    disk_head[4];
};

#endif