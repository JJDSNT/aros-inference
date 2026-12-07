#include <exec/types.h>
#include <string.h>

static ULONG little32(const UBYTE *bytes)
{
    return (ULONG)bytes[0] | (ULONG)bytes[1] << 8 |
           (ULONG)bytes[2] << 16 | (ULONG)bytes[3] << 24;
}

ULONG DecodeWeights(CONST_APTR data, ULONG size, ULONG *digest)
{
    const ULONG counts[] = {208, 3216, 2570};
    const UBYTE *bytes = data;
    ULONG fnv = 2166136261UL;
    if (!bytes || size != 23988 || !digest || sizeof(float) != 4)
        return 1;
    for (unsigned block = 0; block < 3; ++block) {
        if (little32(bytes))
            return 2;
        bytes += 4;
        for (ULONG i = 0; i < counts[block]; ++i, bytes += 4) {
            ULONG bits = little32(bytes);
            float value;
            memcpy(&value, &bits, sizeof(value));
            if (!(value > -256.0f && value < 256.0f))
                return 3;
            const UBYTE *native = (const UBYTE *)&value;
            // Hash the actual big-endian float object representation.
            for (unsigned j = 0; j < 4; ++j)
                fnv = (fnv ^ native[j]) * 16777619UL;
        }
    }
    *digest = fnv;
    return 0;
}
