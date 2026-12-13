/* GCC for the Linux target folds sinf and cosf of one angle into sincosf.
 * The AROS target calls them separately, so route the fold back to the
 * AROS implementations. Build with -fno-builtin to avoid re-folding. */
#include <math.h>

void __wrap_sincosf(float x, float *s, float *c)
{
    *s = sinf(x);
    *c = cosf(x);
}
