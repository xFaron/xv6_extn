#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main() {

  // Based on the code of this system call, it is quite independent from
  // What process it is executing on. As long as it runs, its fine. Using printf
  hello();
  return 0;
}