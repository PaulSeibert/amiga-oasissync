/* Test build only (build/oasissync-count, T19a): every AllocMem of the program's own code is counted,
 * so a test can prove that a run of many files allocates a fixed number of blocks, not one per file.
 * Included with -include before every source file; engine.c prints the count. Never shipped. */
#ifndef COUNTALLOC_H
#define COUNTALLOC_H
#include <exec/types.h>
#include <proto/exec.h>

extern ULONG os_nalloc;

static inline APTR os_counted_alloc(ULONG size, ULONG flags)
{
    os_nalloc++;
    return AllocMem(size, flags);
}
#undef AllocMem
#define AllocMem(size, flags) os_counted_alloc(size, flags)

#endif
