/* Host build of the AROS stdc math sources used by the E4 host reference.
 * The FreeBSD-derived headers expect a two-level __CONCAT. */
#include <sys/cdefs.h>
#undef __CONCAT
#define __CONCAT1(x, y) x ## y
#define __CONCAT(x, y) __CONCAT1(x, y)
