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
