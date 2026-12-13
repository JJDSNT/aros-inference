#ifndef INF_ADMISSION_H
#define INF_ADMISSION_H

/* Memory admission shared by the backends (ADR 0002). Each backend
 * estimates what an artifact needs from the artifact alone; admission
 * compares that with the memory available now and is the only one that
 * decides. The reserve is the free memory left to the rest of the system
 * after an admitted allocation. */
#include <stdint.h>

#include <exec/memory.h>
#include <proto/exec.h>

#define INF_SYSTEM_RESERVE (16u * 1024 * 1024)

static inline int inf_admit(uint64_t required, uint64_t contiguous)
{
    return AvailMem(MEMF_ANY) >= required + INF_SYSTEM_RESERVE &&
           AvailMem(MEMF_ANY | MEMF_LARGEST) >= contiguous;
}

#endif
