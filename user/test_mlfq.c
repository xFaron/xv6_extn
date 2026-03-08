#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define MAX_PROCS       64
#define SYSCALLS_PER_ROUND 700
#define ITER 150

// ==================== Worker Types ====================

void
cpu_worker(void)
{
  int iter = ITER;
  while (iter > 0) {
    for (volatile long j = 0; j < 200000000L; j++);
    iter--;
  }
  exit(0);
}

void
syscall_worker(void)
{
  int iter = ITER;
  while (iter > 0) {
    for (volatile int i = 0; i < SYSCALLS_PER_ROUND; i++) getpid();
    pause(1);
    iter--;
  }
  exit(0);
}

void
mixed_worker(void)
{
  int iter = ITER;
  int toggle = 0;
  while (iter > 0) {
    if (toggle) {
      for (volatile long j = 0; j < 80000000; j++);
    } else {
      for (int i = 0; i < 200; i++) getpid();
      pause(1);
    }
    toggle = !toggle;
    iter--;
  }
  exit(0);
}

// ==================== Monitoring ====================

void
print_header(int *pids, char *types, int total)
{
  printf("\nPID  ");
  for (int i = 0; i < total; i++)
    printf("%d  ", pids[i]);
  printf("\n");

  printf("Type ");
  for (int i = 0; i < total; i++)
    printf("%c  ", types[i]);
  printf("\n");

  // Divider
  printf("------");
  for (int i = 0; i < total; i++)
    printf("---------");
  printf("\n");
}

void
print_row(int *pids, int *levels, int total, int row)
{
  printf("%d    ", row);
  for (int i = 0; i < total; i++)
    printf("L%d ", levels[i]);
  printf("\n");
}

// ==================== Main ====================

int
main(int argc, char *argv[])
{
  if (argc != 4) {
    printf("Usage: %s <cpu_procs> <syscall_procs> <mixed_procs>\n", argv[0]);
    exit(1);
  }

  int n_cpu    = atoi(argv[1]);
  int n_sys    = atoi(argv[2]);
  int n_mix    = atoi(argv[3]);
  int total    = n_cpu + n_sys + n_mix;

  if (total <= 0 || total > MAX_PROCS) {
    printf("Total processes must be between 1 and %d\n", MAX_PROCS);
    exit(1);
  }

  int  pids[MAX_PROCS];
  char types[MAX_PROCS]; // 'C', 'S', 'M'
  int  prev_levels[MAX_PROCS];
  int  curr_levels[MAX_PROCS];
  int  idx = 0;

  printf("=== MLFQ MONITOR ===\n");
  printf("Spawning: %d CPU | %d Syscall | %d Mixed\n\n", n_cpu, n_sys, n_mix);

  // Spawn CPU workers
  for (int i = 0; i < n_cpu; i++, idx++) {
    pids[idx] = fork();
    if (pids[idx] == 0) cpu_worker();
    types[idx] = 'C';
    prev_levels[idx] = -1; // Force first print
  }

  // Spawn syscall workers
  for (int i = 0; i < n_sys; i++, idx++) {
    pids[idx] = fork();
    if (pids[idx] == 0) syscall_worker();
    types[idx] = 'S';
    prev_levels[idx] = -1;
  }

  // Spawn mixed workers
  for (int i = 0; i < n_mix; i++, idx++) {
    pids[idx] = fork();
    if (pids[idx] == 0) mixed_worker();
    types[idx] = 'M';
    prev_levels[idx] = -1;
  }

  // Give children a moment to start
  pause(2);

  print_header(pids, types, total);

  int row = 0;
  int active = total;

  while (active > 0) {
    // pause(1);

    int changed = 0;
    active = 0;

    for (int i = 0; i < total; i++) {
      if (pids[i] < 0) continue; // Already exited

      struct mlfqinfo info;
      int ret = getmlfqinfo(pids[i], &info);

      if (ret != 0) {
        // Process has exited
        pids[i] = -1;
        curr_levels[i] = -1;
        changed = 1;
        continue;
      }

      active++;
      curr_levels[i] = info.level;
      if (curr_levels[i] != prev_levels[i])
        changed = 1;

      // printf("PID: %d, Lvl: %d\n", pids[i], info.level);
    }
    // printf("\n");

    if (changed) {
      // Print level row
      printf("%d", row++);
      for (int i = 0; i < total; i++) {
        if (pids[i] < 0)
          printf("  %s", "done");
        else
          printf("  L%d", curr_levels[i]);
      }
      printf("\n");

      // Update prev
      for (int i = 0; i < total; i++)
        prev_levels[i] = curr_levels[i];
    }
  }

  printf("\n=== ALL PROCESSES DONE ===\n");
  exit(0);
}