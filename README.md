# Assignement 1 (Extending xv6 with custom system calls)

## Summary

6 system calls were implemented, namely
- `hello()`
- `getpid2()`
- `getppid()`
- `getnumchild()`
- `getsyscount()`
- `getchildsyscount()`

All of these system calls are implemented in the file `custom_syscalls.c`.

Here is the directory structure of all the files for reference

```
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
└── XV6_CODEBASE_SUMMARY.md
```

## Test programs

All the test programs are written in the files test_* . Add them to the user folder, and use the provided Makefile for compilation to test out the programs

## Design choice

All the new system calls were implemented in a seperate file for modularity and convenience for future changes. All these changes in the `custom_syscalls.c` file indicates what all bits were used to make each system call. Also, it avoids tampering with already good files.

1. For reading the process table for certain system calls, the process table was referenced from other files. Similarly `wait_lock` as well.
2. Locking mechanisms were used wherever required. Whenever accessing another process, the `p->lock` was used, and for accessing parent processes, `wait_lock` was also used. `wait_lock` always came first, to follow the memory model.

## Tools used

ChatGPT was used to help clean out the test cases. All the code written in the system calls file is all of my own. No external resources were used other than the xv6 book. Thanks!
