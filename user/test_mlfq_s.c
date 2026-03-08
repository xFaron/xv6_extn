#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define MAX_PROCS       64
#define SYSCALLS_PER_ROUND 600
#define ITER 150

// ==================== Worker Types ====================

void
cpu_worker(void)
{
  int iter = ITER;
  while (iter > 0) {
    for (volatile long j = 0; j < 20000000L; j++);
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
      for (volatile long j = 0; j < 70000000; j++);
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

  printf("------");
  for (int i = 0; i < total; i++)
    printf("---------");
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

  int n_cpu  = atoi(argv[1]);
  int n_sys  = atoi(argv[2]);
  int n_mix  = atoi(argv[3]);
  int total  = n_cpu + n_sys + n_mix;

  if (total <= 0 || total > MAX_PROCS) {
    printf("Total processes must be between 1 and %d\n", MAX_PROCS);
    exit(1);
  }

  int  pids[MAX_PROCS];
  char types[MAX_PROCS];
  int  prev_levels[MAX_PROCS];
  int  curr_levels[MAX_PROCS];
  int  prev_ticks[MAX_PROCS][4];
  int  prev_starved[MAX_PROCS];  // 1 if process was already marked X last row
  int  idx = 0;

  printf("=== MLFQ MONITOR ===\n");
  printf("Spawning: %d CPU | %d Syscall | %d Mixed\n\n", n_cpu, n_sys, n_mix);

  // Spawn CPU workers
  for (int i = 0; i < n_cpu; i++, idx++) {
    pids[idx] = fork();
    if (pids[idx] == 0) cpu_worker();
    types[idx] = 'C';
    prev_levels[idx] = -1;
    prev_starved[idx] = 0;
    for (int k = 0; k < 4; k++) prev_ticks[idx][k] = -1;
  }

  // Spawn syscall workers
  for (int i = 0; i < n_sys; i++, idx++) {
    pids[idx] = fork();
    if (pids[idx] == 0) syscall_worker();
    types[idx] = 'S';
    prev_levels[idx] = -1;
    prev_starved[idx] = 0;
    for (int k = 0; k < 4; k++) prev_ticks[idx][k] = -1;
  }

  // Spawn mixed workers
  for (int i = 0; i < n_mix; i++, idx++) {
    pids[idx] = fork();
    if (pids[idx] == 0) mixed_worker();
    types[idx] = 'M';
    prev_levels[idx] = -1;
    prev_starved[idx] = 0;
    for (int k = 0; k < 4; k++) prev_ticks[idx][k] = -1;
  }

  pause(2);
  print_header(pids, types, total);

  int row = 0;
  int active = total;

  while (active > 0) {
    int changed = 0;
    active = 0;

    for (int i = 0; i < total; i++) {
      if (pids[i] < 0) continue;

      struct mlfqinfo info;
      int ret = getmlfqinfo(pids[i], &info);

      if (ret != 0) {
        pids[i] = -1;
        curr_levels[i] = -1;
        changed = 1;
        continue;
      }

      active++;
      curr_levels[i] = info.level;

      // Check if ticks changed -- if not, process wasn't scheduled (starving)
      int ticks_same = 1;
      for (int k = 0; k < 4; k++) {
        if (info.ticks[k] != prev_ticks[i][k]) {
          ticks_same = 0;
          break;
        }
      }

      if (ticks_same && prev_ticks[i][0] != -1) {
        curr_levels[i] = -2; // Starvation sentinel
        // Only trigger changed if this is newly starved, not already X last row
        if (!prev_starved[i])
          changed = 1;
        prev_starved[i] = 1;
      } else {
        // Process ran -- if it was starved before, that's a change
        if (prev_starved[i])
          changed = 1;
        prev_starved[i] = 0;
        if (curr_levels[i] != prev_levels[i])
          changed = 1;
      }

      for (int k = 0; k < 4; k++)
        prev_ticks[i][k] = info.ticks[k];
    }

    if (changed) {
      printf("%d", row++);
      for (int i = 0; i < total; i++) {
        if (pids[i] < 0)
          printf("  done");
        else if (curr_levels[i] == -2)
          printf("  X");
        else
          printf("  L%d", curr_levels[i]);
      }
      printf("\n");

      // Don't overwrite level with starvation sentinel
      for (int i = 0; i < total; i++)
        if (curr_levels[i] != -2)
          prev_levels[i] = curr_levels[i];
    }
  }

  printf("\n=== ALL PROCESSES DONE ===\n");
  exit(0);
}