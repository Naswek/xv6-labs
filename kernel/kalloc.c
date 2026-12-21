// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;

struct {
  struct spinlock lock;
  struct run *freelist;
} hugemem;


void
kinit()
{
  initlock(&kmem.lock, "kmem");
  initlock(&hugemem.lock, "hugemem");

  freerange(end, (void *)HUGESTART);
  hugeinit((void *)HUGESTART, (void *)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char *)PGROUNDUP((uint64)pa_start);
  for (; p + PGSIZE <= (char *)pa_end; p += PGSIZE)
    kfree(p);
}

void
hugeinit(void *pa_start, void *pa_end)
{
 char *p;
 p = (char *)PGROUNDUPHUGE((uint64)pa_start);
 for (; p + PGSIZEHUGE <= (char *)pa_end; p += PGSIZEHUGE)
   hugefree(p);
}


// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if (((uint64)pa % PGSIZE) != 0 || (char *)pa < end || (uint64)pa >= HUGESTART)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run *)pa;

  acquire(&kmem.lock);
  r->next = kmem.freelist;
  kmem.freelist = r;
  release(&kmem.lock);
}


void
hugefree(void *pa)
{
  struct run *r;

  if (((uint64)pa % PGSIZEHUGE) != 0 || (uint64)pa < HUGESTART || (uint64)pa >= PHYSTOP)
    panic("hugefree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZEHUGE);

  r = (struct run *)pa;

  acquire(&hugemem.lock);
  r->next = hugemem.freelist;
  hugemem.freelist = r;
  release(&hugemem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if (r)
    kmem.freelist = r->next;
  release(&kmem.lock);

  if (r)
    memset((char *)r, 5, PGSIZE); // fill with junk
  return (void *)r;
}


void *
hugealloc(void)
{
  struct run *r;

  acquire(&hugemem.lock);
  r = hugemem.freelist;
  if (r)
    hugemem.freelist = r->next;
  release(&hugemem.lock);
  if (r)
    memset((char *)r, 5, PGSIZEHUGE);
  return (void *)r;
}
