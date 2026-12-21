#include "../kernel/types.h"
#include "../user/user.h"

int
main(void)
{
  int local = 42;
  char *heap = malloc(16);

  if (heap == 0)
    exit(1);

  printf("Code:  %p\n", (void *)main);
  printf("Stack: %p\n", (void *)&local);
  printf("Heap:  %p\n", (void *)heap);

  free(heap);
  exit(0);
}