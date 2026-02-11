#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main()
{
  int parent_pid = getpid2();
  printf("Parent PID (getpid2): %d\n", parent_pid);
  printf("Parent PID (getpid): %d\n", getpid());
  printf("\nNormal execution\n");

  int pid = fork();
  if(pid < 0){
    printf("fork failed\n");
    exit(1);
  }

  if(pid == 0){
    // Child
    printf("Child PID (getpid2): %d\n", getpid2());
    printf("Child PID (getpid): %d\n", getpid());
    printf("Child PPID: %d (should be %d)\n", getppid(), parent_pid);
    exit(0);
  } else {
    wait(0);
  }

  printf("\nOrphan test\n");

  // Orphan test
  pid = fork();
  if(pid == 0){
    pause(10);
    printf("Orphan child PPID (should be 1): %d\n", getppid());
    exit(0);
  } else {
    printf("Parent exiting. Creating orphan\n");
    exit(0);  // parent exits immediately
  }
}
