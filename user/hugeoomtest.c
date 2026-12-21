#include "../kernel/types.h"
#include "../user/user.h"
#define HUGE_SIZE (2 * 1024 * 1024)
#define PAGE_SIZE 4096

void
fail(char *msg)
{
  printf("[FAIL] %s\n", msg);
  exit(1);
}

int
main(void)
{
  printf("DEMOTION OOM TEST\n");

  uint64 old = (uint64)sbrk(0);
  uint64 aligned = (old + HUGE_SIZE - 1)
                 & ~((uint64)HUGE_SIZE - 1);

  if (sbrk(aligned - old) == (char *)-1)
    fail("alignment");

  char *p = sbrk(HUGE_SIZE);
  if (p == (char *)-1)
    fail("allocation");

  for (int i = 0; i < HUGE_SIZE; i += PAGE_SIZE)
    p[i] = (char)(i / PAGE_SIZE);
  printf("[PASS] allocation and initialization\n");

  char *old_break = sbrk(0);
  if (sbrk(-PAGE_SIZE) != (char *)-1)
    fail("expected demotion failure");

  printf("[PASS] OOM returned to user\n");
  if (sbrk(0) != old_break)
    fail("heap size changed");
  
  printf("[PASS] heap size preserved\n");

  for (int i = 0; i < HUGE_SIZE; i += PAGE_SIZE) {
    if (p[i] != (char)(i / PAGE_SIZE))
      fail("data corrupted");
  }

  printf("[PASS] all data preserved\n");

  if (sbrk(-HUGE_SIZE) == (char *)-1)
    fail("deallocation");
  printf("[PASS] deallocation\n");
  printf("DEMOTION OOM TEST PASSED\n");

  exit(0);
}