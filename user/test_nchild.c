#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main()
{
  printf("Initial children count (should be 0): %d\n", getnumchild());

  int i;
  for(i = 0; i < 3; i++){
    int pid = fork();
    if(pid == 0){
      pause(20);  // stay alive
      exit(0);
    }
  }

  pause(10); // let children start
  printf("Children count after 3 forks (should be 3): %d\n", getnumchild());

  // Kill children
  for(i = 0; i < 3; i++)
    wait(0);

  printf("Children count after wait (should be 0): %d\n", getnumchild());

  exit(0);
}
