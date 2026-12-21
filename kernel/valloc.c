#include "riscv.h"
#include "valloc.h"
#include "defs.h"

void
valloc_init(struct vm_allocator *va, uint64 start, uint64 end) {
  struct vm_range range = {.start = start, .end = end};
  va->ranges[0] = range;
  va->count = 1;
}



int
valloc_reserve(struct vm_allocator *va, uint64 start, uint64 end) {
  if (start >= end || start % PGSIZE || end % PGSIZE)
    return -1;
  
  for (int i = 0; i < va->count; i++) {
    struct vm_range curr_range = va->ranges[i];
    if (start >= curr_range.start && end <= curr_range.end) {

      if ((curr_range.start == start) && (curr_range.end == end)) {
        for (int j = i; i < va->count - 1; j++) va->ranges[j] = va->ranges[j+1];
        va->count--;
        return 0;
      }

      if (curr_range.start == start) {
        va->ranges[i].start = end;
        return 0;
      }

      if (curr_range.end == end) {
        va->ranges[i].end = start;
        return 0;
      }

      if (va->count >= MAX_VM_RANGES) {
        return -1;
      }

      for (int j = va->count; j > i+1; j--) {
        va->ranges[j] = va->ranges[j-1];
      }
      
      va->ranges[i].end = start;
      va->ranges[i+1].start = end;
      va->ranges[i+1].end = curr_range.end;
      va->count++;
      return 0;
    } 
  }
  return -1;
}


int
valloc_random(struct vm_allocator *va, uint64 size, uint64 align, uint64 *addr)
{
  if (!size || size % PGSIZE || align < PGSIZE || (align & (align - 1)))
    return -1;

  uint64 total = 0, start = 0;
  for (int i = 0; i < va->count; i++) {
    struct vm_range r = va->ranges[i];

    if (r.end - r.start < size)
      continue;

    uint64 first = (r.start + align - 1) & ~(align - 1);
    uint64 last = (r.end - size) & ~(align - 1);
    if (first > last)
      continue;

    uint64 n = (last - first) / align + 1;
    total += n;
    uint64 index = random_range(0, total);
    if (index < n)
      start = first + index * align;
  }

  if (!total || valloc_reserve(va, start, start + size) < 0)
    return -1;

  *addr = start;
  return 0;
}
