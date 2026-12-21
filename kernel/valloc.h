#include "types.h"
#ifndef VALLOC_H
#define VALLOC_H

#define MAX_VM_RANGES 32
#define ASLR_LIMIT (4UL * 1024 * 1024 * 1024)

struct vm_range {
    uint64 start;
    uint64 end;
};

struct vm_allocator {
    struct vm_range ranges[MAX_VM_RANGES];
    int count;
};
#endif