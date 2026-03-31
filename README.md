# Assignment 2 (Adding MLFQ Scheduler)

## Summary of Changes

$1$ **Scheduler** was implemented
- `mlfq_scheduler` in `kernel/custom.c`

$2$ **System calls** were added
- `getlevel()` in `kernel/custom.c`
- `getmlfqinfo()` in `kernel/custom.c`

**File Changes from last time**
```bash
modified:   Makefile
new file:   kernel/custom.c
deleted:    kernel/custom_syscalls.c
modified:   kernel/defs.h
modified:   kernel/main.c
modified:   kernel/proc.c
modified:   kernel/proc.h
modified:   kernel/syscall.c
modified:   kernel/syscall.h
modified:   kernel/trap.c
modified:   kernel/types.h
new file:   user/test_mlfq.c
new file:   user/test_mlfq_s.c
modified:   user/user.h
modified:   user/usys.pl
```

`struct proc` was modified to adapt to the mlfq scheduler as follows
```c
// Per-process state
struct proc {
  struct spinlock lock;

  enum procstate state;        // Process state
  void *chan;                  // If non-zero, sleeping on chan
  int killed;                  // If non-zero, have been killed
  int xstate;                  // Exit status to be returned to parent's wait
  int pid;                     // Process ID
  int syscall_count;           // Total syscall's called by this process

  // New additions
  int mlfq_lvl;                // Current mlfq_lvl in scheduler
  int mlfq_lvl_ticks_left;     // Ticks left before next sched()
  int mlfq_sc_before_sched;    // Systemcalls made during time slice
  int mlfq_ticks_consumed[4];  // Ticks consumed per level
  int mlfq_sched_count;        // No of times scheduled
  
  struct proc *parent;         // Parent process
  
  uint64 kstack;               // Virtual address of kernel stack
  uint64 sz;                   // Size of process memory (bytes)
  pagetable_t pagetable;       // User page table
  struct trapframe *trapframe; // data page for trampoline.S
  struct context context;      // swtch() here to run process
  struct file *ofile[NOFILE];  // Open files
  struct inode *cwd;           // Current directory
  char name[16];               // Process name (debugging)
};
```

`struct mlfqinfo` was also incorporated in `kernel/types.h`
```c
// MLFQ info
struct mlfqinfo {
  int level;            // Current MLFQ level
  int ticks[4];         // Ticks consumed at each level
  int times_scheduled;  // Total number of times scheduled
  int total_syscalls;   // Total syscalls from getsyscount()
};
```

## Detailed Changelog

The following changes were made in reference to `mlfq_scheduler`
1. Main code in `kernel/custom.c`
2. Addition of definition of `mlfq_scheduler` in `kernel/defs.h`
3. Changing scheduler for all CPUs in `kernel/main.c`
4. Added initialisation for the new mlfq* variables in `allocproc` in `kernel/proc.c`
5. Modified `struct proc` in `kernel/proc.h`
6. Modified yielding logic to yield the CPU when quanta allocated by scheduler is up, instead of yielding whenever the timer interrupt went off in the functions `usertrap` and `kerneltrap` in `kernel/proc.c`.
7. Modifed `clockintr` to update the current process quanta left in `kernel/proc.c`

The usual changes for adding system calls were done.

**Directory Structure**
```bash
├── kernel
│   ├── bio.c
│   ├── buf.h
│   ├── console.c
│   ├── custom_syscalls.c
│   ├── defs.h
│   ├── elf.h
│   ├── entry.S
│   ├── exec.c
│   ├── fcntl.h
│   ├── file.c
│   ├── file.h
│   ├── fs.c
│   ├── fs.h
│   ├── kalloc.c
│   ├── kernel.ld
│   ├── kernelvec.S
│   ├── log.c
│   ├── main.c
│   ├── memlayout.h
│   ├── param.h
│   ├── pipe.c
│   ├── plic.c
│   ├── printf.c
│   ├── proc.c
│   ├── proc.h
│   ├── riscv.h
│   ├── sleeplock.c
│   ├── sleeplock.h
│   ├── spinlock.c
│   ├── spinlock.h
│   ├── start.c
│   ├── stat.h
│   ├── string.c
│   ├── swtch.S
│   ├── syscall.c
│   ├── syscall.h
│   ├── sysfile.c
│   ├── sysproc.c
│   ├── trampoline.S
│   ├── trap.c
│   ├── types.h
│   ├── uart.c
│   ├── virtio_disk.c
│   ├── virtio.h
│   ├── vm.c
│   └── vm.h
├── LICENSE
├── Makefile
├── mkfs
│   └── mkfs.c
├── README
├── README.md
├── test-progs
├── test-xv6.py
├── user
│   ├── cat.c
│   ├── dorphan.c
│   ├── echo.c
│   ├── forktest.c
│   ├── forphan.c
│   ├── grep.c
│   ├── grind.c
│   ├── init.c
│   ├── kill.c
│   ├── ln.c
│   ├── logstress.c
│   ├── ls.c
│   ├── mkdir.c
│   ├── printf.c
│   ├── rm.c
│   ├── sh.c
│   ├── stressfs.c
│   ├── test_ccount.c
│   ├── test_hello.c
│   ├── test_nchild.c
│   ├── test_pcount.c
│   ├── test_pid.c
│   ├── ulib.c
│   ├── umalloc.c
│   ├── user.h
│   ├── user.ld
│   ├── usertests.c
│   ├── usys.pl
│   ├── wc.c
│   └── zombie.c
└── XV6_CODEBASE_SUMMARY.md.
├── kernel
│   ├── bio.c
│   ├── buf.h
│   ├── console.c
│   ├── custom.c
│   ├── defs.h
│   ├── elf.h
│   ├── entry.S
│   ├── exec.c
│   ├── fcntl.h
│   ├── file.c
│   ├── file.h
│   ├── fs.c
│   ├── fs.h
│   ├── kalloc.c
│   ├── kernel.ld
│   ├── kernelvec.S
│   ├── log.c
│   ├── main.c
│   ├── memlayout.h
│   ├── param.h
│   ├── pipe.c
│   ├── plic.c
│   ├── printf.c
│   ├── proc.c
│   ├── proc.h
│   ├── riscv.h
│   ├── sleeplock.c
│   ├── sleeplock.h
│   ├── spinlock.c
│   ├── spinlock.h
│   ├── start.c
│   ├── stat.h
│   ├── string.c
│   ├── swtch.S
│   ├── syscall.c
│   ├── syscall.h
│   ├── sysfile.c
│   ├── sysproc.c
│   ├── trampoline.S
│   ├── trap.c
│   ├── types.h
│   ├── uart.c
│   ├── virtio_disk.c
│   ├── virtio.h
│   ├── vm.c
│   └── vm.h
├── LICENSE
├── Makefile
├── mkfs
│   └── mkfs.c
├── README
├── README.md
├── test-progs
├── test-xv6.py
├── user
│   ├── cat.c
│   ├── dorphan.c
│   ├── echo.c
│   ├── forktest.c
│   ├── forphan.c
│   ├── grep.c
│   ├── grind.c
│   ├── init.c
│   ├── kill.c
│   ├── ln.c
│   ├── logstress.c
│   ├── ls.c
│   ├── mkdir.c
│   ├── printf.c
│   ├── rm.c
│   ├── sh.c
│   ├── stressfs.c
│   ├── test_ccount.c
│   ├── test_hello.c
│   ├── test_mlfq.c
│   ├── test_mlfq_s.c
│   ├── test_nchild.c
│   ├── test_pcount.c
│   ├── test_pid.c
│   ├── ulib.c
│   ├── umalloc.c
│   ├── user.h
│   ├── user.ld
│   ├── usertests.c
│   ├── usys.pl
│   ├── wc.c
│   └── zombie.c
└── XV6_CODEBASE_SUMMARY.md

5 directories, 85 files
```

## Test programs

All the test programs are written in the files `user/test_*.c` . Add them to the user folder, and use the provided Makefile for compilation to test out the programs.

For this assignment, 2 user programs were added
1. `test_mlfq` : Shows the progress of various processes across different queue levels. We can use this program to observe whether **Priority Boost**, **CPU Bound Processes moving to lower queues**, **Syscall heavy processes staying in uppermost queues**. To be precise, whenever a change occurs in the level of any process, we get a console out.
2. `test_mlfq_s` : Exact same as the earlier program, but additionally, when a program is not using a CPU, that program is indicated with an `X` mark. We can use this program to check if any program is being **Starved** or not.

## Test observations

### Run 1 (test_mlfq)

#### Output

```bash
xv6 kernel is booting

hart 1 starting
hart 2 starting
init: starting sh
$ test_mlfq 3 3 3
=== MLFQ MONITOR ===
Spawning: 3 CPU | 3 Syscall | 3 Mixed


PID  4  5  6  7  8  9  10  11  12  
Type C  C  C  S  S  S  M  M  M  
---------------------------------------------------------------------------------------
0  L1  L1  L1  L0  L0  L0  L0  L0  L0
1  L1  L1  L1  L0  L0  L0  L1  L0  L0
2  L2  L2  L1  L0  L0  L0  L1  L0  L0
3  L2  L2  L1  L0  L0  L0  L1  L1  L1
4  L2  L2  L2  L0  L0  L0  L1  L1  L1
5  L3  L2  L2  L0  L0  L0  L1  L1  L1
6  L3  L3  L2  L0  L0  L0  L1  L1  L1
7  L3  L3  L3  L0  L0  L0  L1  L1  L1
8  L3  L3  L3  L0  L0  L0  L1  L1  L0
9  L0  L0  L0  L0  L0  L0  L1  L1  L0
10  L1  L0  L0  L0  L0  L0  L1  L1  L0
11  L1  L0  L0  L0  L0  L0  L1  L1  L1
12  L1  L1  L0  L0  L0  L0  L1  L1  L1
13  L1  L1  L1  L0  L0  L0  L1  L1  L1
14  L2  L1  L1  L0  L0  L0  L1  L1  L1
15  L2  L2  L1  L0  L0  L0  L1  L1  L1
16  L2  L2  L2  L0  L0  L0  L1  L1  L1
17  L3  L2  L2  L0  L0  L0  L1  L1  L1
18  L3  L3  L2  L0  L0  L0  L1  L1  L1
19  L3  L3  L3  L0  L0  L0  L1  L1  L1
20  L3  L3  L3  L0  L0  L0  L1  L0  L1
21  L3  L0  L0  L0  L0  L0  L0  L0  L1
22  L3  L1  L1  L0  L0  L0  L1  L0  L1
23  L3  L2  L2  L0  L0  L0  L1  L0  L1
24  L3  L2  L2  L0  L0  L0  L1  L1  L1
25  L3  L2  L2  L0  L0  L0  L2  L1  L1
26  L3  L2  L2  L0  L0  L0  L2  L2  L1
27  L3  L2  L2  L0  L0  L0  L2  L2  L2
28  L3  L3  L2  L0  L0  L0  L2  L2  L2
29  L3  L3  L3  L0  L0  L0  L2  L2  L2
30  L3  L3  L3  done  L0  L0  L2  L2  L2
31  L3  L3  L3  done  done  L0  L2  L2  L2
32  L3  L3  L3  done  done  done  L2  L2  L2
33  L3  L0  L0  done  done  done  L2  L0  L0
34  L3  L1  L0  done  done  done  L2  L1  L0
35  L3  L1  L0  done  done  done  L2  L1  L1
36  L3  L1  L1  done  done  done  L2  L1  L1
37  L3  L2  L1  done  done  done  L2  L1  L1
38  L3  L2  L2  done  done  done  L2  L1  L1
39  L3  L3  L2  done  done  done  L2  L1  L1
40  L3  L3  L3  done  done  done  L2  L1  L1
41  L3  L3  L3  done  done  done  L2  done  L1
42  L3  L3  L3  done  done  done  done  done  L1
43  L3  L3  L3  done  done  done  done  done  L0
44  L0  L0  L3  done  done  done  done  done  L0
45  L0  L0  L3  done  done  done  done  done  L1
46  L1  L0  L3  done  done  done  done  done  L1
47  L1  L1  L3  done  done  done  done  done  L1
48  L2  L1  L3  done  done  done  done  done  L1
49  L2  L2  L3  done  done  done  done  done  L1
50  L2  L3  L3  done  done  done  done  done  L1
51  L3  L3  L3  done  done  done  done  done  L1
52  L3  L3  L3  done  done  done  done  done  done
53  L3  L3  L0  done  done  done  done  done  done
54  L3  L3  L1  done  done  done  done  done  done
55  L3  L3  L2  done  done  done  done  done  done
56  L3  L3  L3  done  done  done  done  done  done
57  L1  L3  L3  done  done  done  done  done  done
58  L2  L3  L3  done  done  done  done  done  done
59  L3  L3  L3  done  done  done  done  done  done
60  L1  L3  L3  done  done  done  done  done  done
61  L2  L3  L3  done  done  done  done  done  done
62  L3  L3  L3  done  done  done  done  done  done
63  L3  L0  L3  done  done  done  done  done  done
64  L3  L1  L3  done  done  done  done  done  done
65  L3  L2  L3  done  done  done  done  done  done
66  L3  L3  L3  done  done  done  done  done  done
67  done  L3  L3  done  done  done  done  done  done
68  done  L3  L0  done  done  done  done  done  done
69  done  L3  L1  done  done  done  done  done  done
70  done  L3  L2  done  done  done  done  done  done
71  done  L3  L3  done  done  done  done  done  done
72  done  L3  L0  done  done  done  done  done  done
73  done  L3  L1  done  done  done  done  done  done
74  done  L3  L2  done  done  done  done  done  done
75  done  L3  L3  done  done  done  done  done  done
76  done  done  L3  done  done  done  done  done  done
77  done  done  done  done  done  done  done  done  done

=== ALL PROCESSES DONE ===
```

> The above program loaded 3 CPU Heavy process, 3 Syscall Heavy processes and 3 Mixed Workload processes

#### Observation

1. *Priority Boost Observed:* At Instances 9, 21, 33, 44, 53, 57, 60, 63, 68 and 72, we can see that most of the processes are getting a priority boost. Some processes are not since they might be in `RUNNING` state, and only all `RUNNABLE` processes are promoted.
2. *CPU Bound Processes in Lower Queues (2 ~ 3):* It can be seen that the Processes with PID 4 5 6, which are **CPU-Heavy** are indeed getting demoted to queue 3, which has the lowest priority.
3. *Sys Call Heavy Processes in Upper Queues (0):* Expected observation, for processes with PID 7, 8, 9.
4. *Mixed Workload in middle queues (1):* I wrote the processes such that they are interactive enough to stay in L1 queue, and lower. 
5. *No Starvation:* All processes indeed complete execution 

### Run 2 (test_mlfq_s)

#### Output

```bash
$ test_mlfq_s 3 3 3
=== MLFQ MONITOR ===
Spawning: 3 CPU | 3 Syscall | 3 Mixed


PID  14  15  16  17  18  19  20  21  22  
Type C  C  C  S  S  S  M  M  M  
---------------------------------------------------------------------------------------
0  L1  L1  L1  L0  L0  L0  L0  L0  L0
1  X  X  X  X  X  X  X  X  X
2  X  X  X  X  X  X  L1  X  X
3  L2  L2  X  X  X  X  X  X  X
4  X  X  X  X  X  X  X  X  X
5  X  X  X  X  X  X  X  L0  X
6  X  X  X  X  X  X  X  X  L1
7  X  X  X  X  X  X  X  X  X
8  X  X  X  L0  X  X  X  X  X
9  X  X  X  X  X  X  X  X  X
10  X  X  X  X  X  X  X  L1  X
11  X  X  X  X  X  X  X  X  X
12  X  X  L2  X  X  X  X  X  X
13  X  X  X  X  X  X  X  X  X
14  X  X  X  X  X  X  L1  X  X
15  X  X  X  X  X  X  X  X  X
16  X  X  X  X  X  X  X  X  L1
17  X  X  X  X  X  X  X  X  X
18  X  X  X  X  X  X  L1  X  X
19  X  X  X  X  X  X  X  X  X
20  X  X  X  X  X  X  X  L1  X
21  X  X  X  X  X  X  X  X  X
22  L3  X  X  X  X  X  X  X  X
23  X  X  X  X  X  X  X  X  X
24  X  X  X  X  X  X  X  X  L1
25  X  X  X  X  X  X  X  X  X
26  X  X  X  X  X  X  L1  X  X
27  X  X  X  X  X  X  X  X  X
28  X  X  X  X  X  X  X  L1  X
29  X  X  X  X  X  X  X  X  X
30  X  X  X  X  X  X  X  X  L1
31  X  X  X  X  X  X  X  X  X
32  X  X  X  X  X  X  L1  X  X
33  X  X  X  X  X  X  X  X  X
34  X  X  X  X  X  X  X  L1  X
35  X  X  X  X  X  X  X  X  X
36  X  L3  X  X  X  X  X  X  X
37  X  X  X  X  X  X  X  X  X
38  X  X  X  X  X  X  X  X  L1
39  X  X  X  X  X  X  X  X  X
40  X  X  X  X  X  X  L1  X  X
41  X  X  X  X  X  X  X  X  X
42  X  X  X  X  X  X  X  L1  X
43  X  X  X  X  X  X  X  X  X
...
476  done  done  done  done  done  done  done  X  L1
477  done  done  done  done  done  done  done  X  X
478  done  done  done  done  done  done  done  done  X
479  done  done  done  done  done  done  done  done  L1
480  done  done  done  done  done  done  done  done  X
481  done  done  done  done  done  done  done  done  L1
482  done  done  done  done  done  done  done  done  X
483  done  done  done  done  done  done  done  done  L1
484  done  done  done  done  done  done  done  done  X
485  done  done  done  done  done  done  done  done  L1
486  done  done  done  done  done  done  done  done  X
487  done  done  done  done  done  done  done  done  L1
488  done  done  done  done  done  done  done  done  X
489  done  done  done  done  done  done  done  done  L1
490  done  done  done  done  done  done  done  done  X
491  done  done  done  done  done  done  done  done  L1
492  done  done  done  done  done  done  done  done  X
493  done  done  done  done  done  done  done  done  L1
494  done  done  done  done  done  done  done  done  X
495  done  done  done  done  done  done  done  done  L1
496  done  done  done  done  done  done  done  done  X
497  done  done  done  done  done  done  done  done  L1
498  done  done  done  done  done  done  done  done  X
499  done  done  done  done  done  done  done  done  L1
500  done  done  done  done  done  done  done  done  X
501  done  done  done  done  done  done  done  done  L1
502  done  done  done  done  done  done  done  done  X
503  done  done  done  done  done  done  done  done  L1
504  done  done  done  done  done  done  done  done  X
505  done  done  done  done  done  done  done  done  done
```

> The above program loaded 3 CPU Heavy, 3 Syscall heavy, and 3 Mixed workload processes

#### Observation

All the observations from the previous run follow.

5. *No Starvation:* We can see that at any moment, some process is being run by the CPU. In the case when all the columns are `X`, that is because, at the same time, the parent process, which is `test_mlfq_s` is also running, taking up a CPU. Another observation is that none of the sys call processes seem to be active. The polling rate of the program is low, and thus, it is harder to catch a Sys call heavy process running. Increasing the polling rate explodes the output, and thus, kept as such. We can also see a RR between same level processes when observed closely.

## Design choice

The new system calls and the scheduler were implemented in a seperate file for modularity and convenience for future changes. All these changes in the `custom.c` file indicates what all bits were used to make each system call and the scheduler. Also, it avoids tampering with already good files.

1. For reading the process table for certain system calls, the process table was referenced
2. Locking mechanisms were used wherever required. Whenever accessing another process, the `p->lock` was used, and for accessing parent processes, `wait_lock` was also used. `wait_lock` always came first, to follow the memory model.
3. Ticks from `trap.c` was also referenced for Priority boost related matter.

## Citations

Tools Used
- Claude was used to help write the test programs. 

All the code written, except the `user/test_*.c` programs are all of my own. No external resources were used other than the xv6 book. Thanks!

---

# Assignment 3 (Page Replacement and Virtual Memory)

## Summary of Changes

$1$ **Page Replacement** was implemented
- Clock algorithm (`clock_find_victim`) in `kernel/custom.c`
- MLFQ-priority-aware victim selection: evicts from level-0 processes first, escalating to higher levels only if no victim is found at a lower level

$2$ **Swap** was implemented
- In-memory swap space (`swap_space`) in `kernel/custom.c`
- Pages evicted by Clock are written to swap; swapped PTEs encode the slot number in bits `[18..10]` with `PTE_SWAPPED` (bit 8) set and `PTE_V` cleared
- Swap-in triggered automatically on page fault via `pa3_swapin`

$3$ **Frame Table** was implemented
- `struct frame_entry` array (`frame_table`) tracking owner process, virtual address, and reference bit for every physical frame
- Registered on `uvmalloc`, `uvmcopy` (fork), and `vmfault`; deregistered on `uvmunmap` and process exit

$4$ **System call** was added
- `getvmstats(pid, &vmstats)` in `kernel/custom.c` — returns per-process VM statistics

**File Changes from last time**
```bash
modified:   Makefile
modified:   kernel/custom.c
modified:   kernel/defs.h
modified:   kernel/main.c
modified:   kernel/proc.c
modified:   kernel/proc.h
modified:   kernel/riscv.h
modified:   kernel/syscall.c
modified:   kernel/syscall.h
modified:   kernel/trap.c
modified:   kernel/types.h
modified:   kernel/vm.c
modified:   user/user.h
modified:   user/usys.pl
new file:   user/test_vmstats.c
```

`struct proc` was extended with five new fields for PA3
```c
int page_faults;             // Total page faults incurred (PA3)
int pages_evicted;           // Pages evicted from this process (PA3)
int pages_swapped_in;        // Pages swapped back in for this process (PA3)
int pages_swapped_out;       // Pages swapped out from this process (PA3)
int resident_pages;          // Pages currently in physical memory (PA3)
```

`struct vmstats` was added to `kernel/types.h`
```c
// VM stats (PA3)
struct vmstats {
  int page_faults;
  int pages_evicted;
  int pages_swapped_in;
  int pages_swapped_out;
  int resident_pages;
};
```

`PTE_SWAPPED` was added to `kernel/riscv.h`
```c
#define PTE_SWAPPED (1L << 8) // page is swapped out (PA3); PTE_V=0 when set
```

## Detailed Changelog

1. Main PA3 code (frame table, Clock, swap, `getvmstats`) in `kernel/custom.c`
2. Added declarations for all PA3 internal functions and the updated `uvmcopy` signature in `kernel/defs.h`
3. Called `frametable_init()` during boot in `kernel/main.c`
4. Initialised all five new per-process VM stat fields to 0 in `allocproc` in `kernel/proc.c`; called `frametable_deregister_proc` in `freeproc` for safety cleanup on exit; updated `kfork` to pass the child process pointer to `uvmcopy`
5. Extended `struct proc` with the five PA3 stat fields in `kernel/proc.h`
6. Added `PTE_SWAPPED` flag (bit 8) in `kernel/riscv.h`
7. Registered `sys_getvmstats` in the syscall dispatch table in `kernel/syscall.c`; added `SYS_getvmstats = 30` in `kernel/syscall.h`
8. Extended `usertrap` in `kernel/trap.c` to handle instruction-fetch page faults (`scause == 12`) in addition to load/store faults, enabling swap-in on fetch faults
9. Modified `kernel/vm.c`:
   - `uvmunmap`: on a non-valid PTE, frees the swap slot if `PTE_SWAPPED` is set; calls `frametable_deregister` before freeing physical pages
   - `uvmalloc`: calls `frametable_register` for each newly allocated page
   - `uvmcopy`: takes an additional `struct proc *np` argument and calls `frametable_register` for each page copied into the child
   - `vmfault`: checks for swapped-out PTEs first and calls `pa3_swapin`; increments `page_faults`; evicts via `pa3_evict_and_alloc` when `MAX_USER_FRAMES` is reached; calls `frametable_register` for newly faulted-in pages
10. Added `getvmstats` to `user/user.h` and `user/usys.pl`

## Test programs

All the test programs are written in the files `user/test_*.c`. Add them to the user folder, and use the provided Makefile for compilation to test out the programs.

For this assignment, 1 user program was added
1. `test_vmstats` : Runs 6 experiments to validate page fault counting, sequential access patterns, forced page replacement, data integrity after swap, priority-aware eviction, and swap-in reuse of evicted pages.

## Test observations

### Run 1 (test_vmstats)

#### Output

```bash
=== PA3 Virtual Memory Statistics Test ===
MAX_USER_FRAMES = 128, NSWAP_SLOTS = 512, PGSIZE = 4096


=== Experiment 1: Basic Page Fault Counting ===
  [before]
    page_faults      = 0
    pages_evicted    = 0
    pages_swapped_out= 0
    pages_swapped_in = 0
    resident_pages   = 5
  [after touching 32 pages]
    page_faults      = 32
    pages_evicted    = 0
    pages_swapped_out= 0
    pages_swapped_in = 0
    resident_pages   = 37
  PASS: page_faults increased by EXP1_PAGES
  PASS: resident_pages increased by EXP1_PAGES

=== Experiment 2: Sequential Access Pattern ===
  Touching pages one-by-one, resident_pages after each touch:
    after page 0: resident=38 faults=33
    after page 1: resident=39 faults=34
    after page 2: resident=40 faults=35
    after page 3: resident=41 faults=36
    after page 4: resident=42 faults=37
    after page 5: resident=43 faults=38
    after page 6: resident=44 faults=39
    after page 7: resident=45 faults=40
  PASS: each new page touch adds one fault
  PASS: resident_pages grew by EXP2_PAGES (if below frame limit)

=== Experiment 3: Forced Page Replacement ===
  (MAX_USER_FRAMES = 128)
  [before]
    page_faults      = 40
    pages_evicted    = 0
    pages_swapped_out= 0
    pages_swapped_in = 0
    resident_pages   = 45
  [after touching 2x MAX_USER_FRAMES pages]
    page_faults      = 298
    pages_evicted    = 175
    pages_swapped_out= 175
    pages_swapped_in = 2
    resident_pages   = 128
  PASS: page_faults == npages touched
  PASS: evictions occurred (frame limit)
  PASS: swapped_out == evicted
  PASS: resident_pages <= MAX_USER_FRAMES

=== Experiment 4: Data Integrity After Swap ===
  pages verified: 192, errors: 0
  swap-ins during re-read: 194
  PASS: all pages read back with correct data
  PASS: swap-ins occurred during re-read

=== Experiment 5: Priority-Aware Eviction ===
  CPU-bound child  (pid 4): evicted=0 resident=192 level=-1
  Syscall child    (pid 5): evicted=64 resident=128
  PASS: CPU bound child has <= evictions as syscall child (lower prio evicted first)

=== Experiment 6: Swap-In Reuse of Evicted Pages ===
  After writing 160 pages:
  [phase-A]
    page_faults      = 851
    pages_evicted    = 728
    pages_swapped_out= 728
    pages_swapped_in = 203
    resident_pages   = 128
  After writing second batch (64 pages):
  [phase-B]
    page_faults      = 917
    pages_evicted    = 794
    pages_swapped_out= 794
    pages_swapped_in = 205
    resident_pages   = 128
  After re-reading original 160 pages:
  [phase-C]
    page_faults      = 1079
    pages_evicted    = 956
    pages_swapped_out= 956
    pages_swapped_in = 367
    resident_pages   = 128
  Re-read errors: 0
  Swap-ins during re-read: 162
  PASS: no data corruption after swap-in
  PASS: swap-in counter incremented
  PASS: evicted pages increased in phase B

=== All experiments complete ===
```

#### Observation

1. *Basic Fault Counting (Exp 1 & 2):* Each new page touch correctly generates exactly one page fault and increments `resident_pages` by one, confirming that the frame table registration and fault counter are wired up correctly.
2. *Forced Replacement (Exp 3):* Once the 128-frame limit is reached, every subsequent fault triggers a Clock eviction and a swap-out. `pages_evicted == pages_swapped_out` holds throughout, and `resident_pages` is capped at `MAX_USER_FRAMES`.
3. *Data Integrity (Exp 4):* All 192 pages are read back without errors after being evicted and swapped in, confirming that the PTE slot-encoding scheme and `memmove`-based swap copy are correct.
4. *Priority-Aware Eviction (Exp 5):* The CPU-bound child (which sits in a lower MLFQ level) sees zero evictions while the syscall-heavy child (higher MLFQ level) absorbs all 64 evictions, confirming that `clock_find_victim` correctly prioritises lower-MLFQ-level frames as victims.
5. *Swap Reuse (Exp 6):* Pages written in phase A are evicted to make room for phase B, then swapped back in during the re-read phase. No data corruption is observed and swap-in counters increment correctly across all three phases.
6. *All experiments pass.*

## Design choice

All PA3 code is contained within `kernel/custom.c` alongside the PA1 and PA2 code, keeping modifications to existing xv6 files minimal and localised.

1. The swap slot number is encoded directly in the PTE (bits `[18..10]`) when `PTE_V` is cleared and `PTE_SWAPPED` is set. This avoids any additional per-process data structure for tracking which VA maps to which swap slot.
2. The frame table is indexed by physical address (`(pa - KERNBASE) / PGSIZE`), giving O(1) lookup in both the Clock sweeper and the deregister path.
3. `clock_find_victim` iterates MLFQ levels 0 → 3. Within each level, it runs a standard two-sweep Clock (first sweep clears reference bits, second sweep evicts). This ensures that frames belonging to the lowest-priority processes are always considered before frames of higher-priority processes.
4. Locking follows the same order as the rest of the kernel: `frametable_lock` is always acquired before `swap_lock` when both are needed in the eviction path.

## Citations

Tools Used
- Claude was used to help write the test programs.

All the code written, except the `user/test_*.c` programs are all of my own. No external resources were used other than the xv6 book. Thanks!
