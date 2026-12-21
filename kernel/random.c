
#include "riscv.h"
#include "defs.h"
#include "spinlock.h"

struct {
  struct spinlock lock;
  uint64 state;
} rng;

void random_init(void);
uint64 random_next(void);
uint64 random_range(uint64 min, uint64 max);


void
randominit() {
  initlock(&rng.lock, "rng");
  rng.state = r_time();
  if (rng.state == 0) {
    rng.state = 156;
  }
}

uint64
random_next(void) {
  acquire(&rng.lock);
  uint64 x = rng.state;

  x ^= x << 13;
  x ^= x >> 7;
  x ^= x << 17;

  rng.state = x;
  release(&rng.lock);
  return x;
}

uint64
random_range(uint64 min, uint64 max) {  
  uint64 size = max - min;
  if (min >= max) {
    panic("random_range: invalid range");
  }

  uint64 random = random_next();
  return min + random % size;
}