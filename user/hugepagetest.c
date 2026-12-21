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

void
check_data(char *p, int size)
{
  for (int i = 0; i < size; i += PAGE_SIZE) {
    if (p[i] != (char)(i / PAGE_SIZE))
      fail("data corrupted");
  }
}

void
test_lazy(void)
{
  uint64 old = (uint64)sbrk(0);
  uint64 aligned = (old + HUGE_SIZE - 1) & ~((uint64)HUGE_SIZE - 1);

  if (sbrk(aligned - old) == (char *)-1)
    fail("lazy alignment");
  printf("[LAZY] Reserving memory\n");

  char *p = sbrklazy(HUGE_SIZE);
  if (p == (char *)-1)
    fail("lazy reservation");

  printf("[LAZY] First access\n");
  p[12345] = 42;

  if (p[12345] != 42)
    fail("lazy access");

  printf("[PASS] lazy access\n");

  if (sbrk(-HUGE_SIZE) == (char *)-1)
    fail("lazy deallocation");

  printf("[PASS] lazy huge page\n");
}

int
main(void)
{
  printf("=== HUGE PAGES TEST ===\n");
  test_lazy();
  uint64 old = (uint64)sbrk(0);
  uint64 aligned = (old + HUGE_SIZE - 1) & ~((uint64)HUGE_SIZE - 1);

  if (sbrk(aligned - old) == (char *)-1)
    fail("alignment");

  char *p = sbrk(HUGE_SIZE);
  if (p == (char *)-1)
    fail("allocation");

  printf("[PASS] allocation\n");
  for (int i = 0; i < HUGE_SIZE; i += PAGE_SIZE)
    p[i] = (char)(i / PAGE_SIZE);

  check_data(p, HUGE_SIZE);
  printf("[PASS] read/write\n");
  int pid = fork();

  if (pid < 0)
    fail("fork");

  if (pid == 0) {
    check_data(p, HUGE_SIZE);
    p[0] = 42;
    exit(0);
  }

  int status;
  wait(&status);

  if (status != 0)
    fail("child process");

  check_data(p, HUGE_SIZE);
  printf("[PASS] fork and isolation\n");

  if (sbrk(-PAGE_SIZE) == (char *)-1)
    fail("demotion");

  check_data(p, HUGE_SIZE - PAGE_SIZE);
  printf("[PASS] demotion and data preservation\n");
  char *tail = sbrk(PAGE_SIZE);

  if (tail == (char *)-1)
    fail("reallocation");

  if (tail != p + HUGE_SIZE - PAGE_SIZE)
    fail("wrong virtual address");
  tail[0] = 17;

  if (tail[0] != 17)
    fail("reallocation access");
  printf("[PASS] reallocation\n");

  if (sbrk(-HUGE_SIZE) == (char *)-1)
    fail("deallocation");

  printf("[PASS] deallocation\n");
  printf("ALL HUGE PAGES TESTS PASSED\n");
  exit(0);
}



