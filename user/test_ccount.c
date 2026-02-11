#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define NCHILD 10

void
child_work(int id)
{
  // Vary behavior per child
  if(id == 0){
    // many syscalls
    getpid2();
    getppid();
    getpid2();
    getppid();
  }
  else if(id == 1){
    // minimal syscalls
    getpid2();
  }
  else{
    // no tracked syscalls
  }

  // sleep staggered so parent observes different states
  pause(5 + id * 5);
  exit(0);
}

int
main()
{
  int pids[NCHILD];

  printf("=== Forking children ===\n");

  for(int i = 0; i < NCHILD; i++){
    int pid = fork();
    if(pid < 0){
      printf("fork failed\n");
      exit(1);
    }
    if(pid == 0){
      child_work(i % 3);
    }
    pids[i] = pid;
  }

  pause(2);

  printf("Live (Non Zombie) children reported: %d (should be %d)\n", getnumchild(), NCHILD);

  // Check syscall counts while children are alive
  printf("Child syscall count should be a sequence of 4, 1, 0, 4, 1, 0, 4...\n");
  for(int i = 0; i < NCHILD; i++){
    int val = getchildsyscount(pids[i]);
    printf("Child %d syscall count: %d\n", i, val);
  }

  // Rapid repeated queries (race-style stress)
  printf("=== Rapid polling ===\n");
  for(int r = 0; r < 10; r++){
    for(int i = 0; i < NCHILD; i++){
      getchildsyscount(pids[i]);
    }
  }
  
  // Wait out all children
  for (int i = 0; i < NCHILD; i++) {
    wait(0);
  }

  printf("Waited out all children\n");

  // Query all again after reaping
  for(int i = 0; i < NCHILD; i++){
    int val = getchildsyscount(pids[i]);
    printf("After reap child %d: %d (expected -1)\n", i, val);
  }

  // Random invalid PID tests
  printf("Invalid PID 0: %d\n", getchildsyscount(0));
  printf("Invalid PID -5: %d\n", getchildsyscount(-5));
  printf("Invalid PID huge: %d\n", getchildsyscount(99999));

  printf("=== Done ===\n");
  exit(0);
}
