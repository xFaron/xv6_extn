#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void
spam_syscalls(int n)
{
  for(int i = 0; i < n; i++){
    getpid();
  }
}

int
main()
{
  printf("For cases with error, error will be printed\n");
  printf("=== Basic monotonicity test ===\n");

  int a = getsyscount();
  getpid();
  int b = getsyscount();

  printf("Initial: %d, After one getpid(), one getsyscount(): %d\n", a, b);
  if(b - a != 2)
    printf("ERROR!\n");

  printf("\n=== Rapid burst test ===\n");

  int before = getsyscount();
  spam_syscalls(50);
  int after = getsyscount();

  printf("Before: %d, After 50 getpid(), 1 getsyscount(): %d\n", before, after);
  if(after - before != 51)
    printf("ERROR!\n");

  printf("\n=== Fork test ===\n");

  int parent_before = getsyscount();

  int pid = fork();
  if(pid < 0){
    printf("fork failed\n");
    exit(1);
  }

  if(pid == 0){
    // Child path
    int child_initial = getsyscount();
    
    // Child spams syscalls
    spam_syscalls(30);
    
    int child_after = getsyscount();
    printf("Child initial count: %d\n", child_initial);
    printf("Child after 30 getpid(), 1 getsyscount(): %d\n", child_after);

    if (child_after - child_initial != 31) {
      printf("ERROR!");
    }

    exit(0);
  } else {
    wait(0);

    int parent_after = getsyscount();
    printf("Parent before fork: %d, after wait: %d\n", parent_before, parent_after);
  }

  printf("\n=== Self-count consistency ===\n");

  int x1 = getsyscount();
  int x2 = getsyscount();
  int x3 = getsyscount();

  printf("x1=%d x2=%d x3=%d\n", x1, x2, x3);

  if (x3 != x2 + 1 && x2 != x1 + 1) {
    printf("ERROR!");
  }

  printf("\n=== Parallel child isolation ===\n");

  int pid2 = fork();
  if(pid2 == 0){
    int c_before = getsyscount();
    spam_syscalls(20);
    int c_after = getsyscount();
    printf("Child delta: %d\n", c_after - c_before);
    if (c_after - c_before != 21) {
      printf("ERROR!");
    }
    exit(0);
  } else {
    int p_before = getsyscount();
    wait(0);
    int p_after = getsyscount();
    printf("Parent delta while child ran: %d\n", p_after - p_before);
    if (p_after - p_before != 2) {
      printf("ERROR!");
    }
  }

  printf("\n=== Large burst stress ===\n");

  before = getsyscount();
  spam_syscalls(200);
  after = getsyscount();
  printf("After 201 more calls, difference: %d\n", after - before);

  if (after - before != 201) {
    printf("ERROR!");
  }

  printf("\n=== Done ===\n");
  exit(0);
}
