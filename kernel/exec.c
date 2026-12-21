#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#include "elf.h"
#include "valloc.h"

static int loadseg(pde_t *, uint64, struct inode *, uint, uint);

// map ELF permissions to PTE permission bits.
int
flags2perm(int flags)
{
  int perm = 0;
  if (flags & 0x1)
    perm = PTE_X;
  if (flags & 0x2)
    perm |= PTE_W;
  return perm;
}

//
// the implementation of the exec() system call
//
int
kexec(char *path, char **argv)
{
  char *s, *last;
  int i, off;
  uint64 argc, sz = 0, sp, ustack[MAXARG], stackbase;
  struct elfhdr elf;
  struct inode *ip;
  struct proghdr ph;
  pagetable_t pagetable = 0, oldpagetable;
  struct proc *p = myproc();
  struct vm_allocator va;
  uint64 stack_size = (USERSTACK + 1) * PGSIZE;
  uint64 stack_addr;
  uint64 heap_size = 2UL * 1024 * 1024 * 1024;
  uint64 heap_start;

  begin_op();

  // Open the executable file.
  if ((ip = namei(path)) == 0) {
    end_op();
    return -1;
  }
  ilock(ip);

  valloc_init(&va, 0, ASLR_LIMIT);
  // Read the ELF header.
  if (readi(ip, 0, (uint64)&elf, 0, sizeof(elf)) != sizeof(elf))
    goto bad;

  // Is this really an ELF file?
  if (elf.magic != ELF_MAGIC)
    goto bad;

  if ((pagetable = proc_pagetable(p)) == 0)
    goto bad;

  if (valloc_random(&va, heap_size, PGSIZE, &heap_start) < 0)
    goto bad;
  uint64 heap_limit = heap_start + heap_size;
  uint64 image_size = 0, image_base;  
  for (i = 0, off = elf.phoff; i < elf.phnum; i++, off += sizeof(ph)) {
    if (readi(ip, 0, (uint64)&ph, off, sizeof(ph)) != sizeof(ph)) {
      goto bad;
    }
  
    if (ph.type == ELF_PROG_LOAD && ph.vaddr + ph.memsz > image_size) {
        image_size = ph.vaddr + ph.memsz;
      }
  }

  image_base = 0; 
  if (valloc_reserve(&va, image_base, image_base + PGROUNDUP(image_size)) < 0)
      goto bad;
  
  // Load program into memory.
  for (i = 0, off = elf.phoff; i < elf.phnum; i++, off += sizeof(ph)) {
    if (readi(ip, 0, (uint64)&ph, off, sizeof(ph)) != sizeof(ph))
      goto bad;
    if (ph.type != ELF_PROG_LOAD)
      continue;
    if (ph.memsz < ph.filesz)
      goto bad;
    if (ph.vaddr + ph.memsz < ph.vaddr)
      goto bad;
    if (ph.vaddr % PGSIZE != 0)
      goto bad;
    uint64 sz1;
    if ((sz1 = uvmalloc(pagetable, image_base + ph.vaddr,  image_base + ph.vaddr + ph.memsz, flags2perm(ph.flags))) == 0)
      goto bad;
    if (sz1 > sz) {
      sz = sz1;
    }
    if (loadseg(pagetable, ph.vaddr + image_base, ip, ph.off, ph.filesz) < 0)
      goto bad;
  }
  
  
  iunlockput(ip);
  end_op();
  ip = 0;
  p = myproc();
  uint64 oldsz = p->vm_end;

  // Allocate some pages at the next page boundary.
  // Make the first inaccessible as a stack guard.
  // Use the rest as the user stack.
  
  
  if (valloc_random(&va, stack_size, PGSIZE, &stack_addr) < 0)
    goto bad;

  


  sz = PGROUNDUP(sz);
  uint64 sz1;
  if ((sz1 = uvmalloc(pagetable, stack_addr, stack_addr + stack_size, PTE_W)) ==
      0)
    goto bad;
  if (sz1 > sz)
    sz = sz1;
  uvmclear(pagetable, stack_addr);
  sp = stack_size + stack_addr;
  stackbase = stack_addr + PGSIZE;

  // Copy argument strings into new stack, remember their
  // addresses in ustack[].
  for (argc = 0; argv[argc]; argc++) {
    sp -= strlen(argv[argc]) + 1;
    sp -= sp % 16; // riscv sp must be 16-byte aligned
    if (sp < stackbase)
      goto bad;
    if (copyout(pagetable, sz, sp, argv[argc], strlen(argv[argc]) + 1) < 0)
      goto bad;
    ustack[argc] = sp;
  }
  ustack[argc] = 0;

  // push a copy of ustack[], the array of argv[] pointers.
  sp -= (argc + 1) * sizeof(uint64);
  sp -= sp % 16;
  if (sp < stackbase)
    goto bad;
  if (copyout(pagetable, sz, sp, (char *)ustack, (argc + 1) * sizeof(uint64)) <
      0)
    goto bad;

  // a0 and a1 contain arguments to user main(argc, argv)
  // argc is returned via the system call return
  // value, which goes in a0.
  uint64 heap_end = uvmalloc(pagetable, heap_start, heap_start + PGSIZE, PTE_W);
  
  if (heap_end == 0)
    goto bad;
  
  if (heap_end > sz)
    sz = heap_end;
  
  p->trapframe->a1 = sp;

  // Save program name for debugging.
  for (last = s = path; *s; s++)
    if (*s == '/')
      last = s + 1;
  safestrcpy(p->name, last, sizeof(p->name));

  // Commit to the user image.
  oldpagetable = p->pagetable;
  p->pagetable = pagetable;
  
  p->valloc = va;
  p->heap_start = heap_start;
  p->heap_limit = heap_limit;
  p->stack_bottom = stackbase;
  p->stack_top = stack_addr + stack_size;
  p->sz = heap_end;
  p->vm_end = sz > heap_start ? sz : heap_start;
  p->trapframe->epc = image_base + elf.entry;
  p->trapframe->sp = sp;
  
  proc_freepagetable(oldpagetable, oldsz);
  return argc;

bad:
  if (pagetable)
    proc_freepagetable(pagetable, sz);
  if (ip) {
    iunlockput(ip);
    end_op();
  }
  return -1;
}

// Load an ELF program segment into pagetable at virtual address va.
// va must be page-aligned
// and the pages from va to va+sz must already be mapped.
// Returns 0 on success, -1 on failure.
static int
loadseg(pagetable_t pagetable, uint64 va, struct inode *ip, uint offset,
        uint sz)
{
  uint i, n;
  uint64 pa;

  for (i = 0; i < sz; i += PGSIZE) {
    pa = walkaddr(pagetable, va + i);
    if (pa == 0)
      panic("loadseg: address should exist");
    if (sz - i < PGSIZE)
      n = sz - i;
    else
      n = PGSIZE;
    if (readi(ip, 0, (uint64)pa, offset + i, n) != n)
      return -1;
  }

  return 0;
}
