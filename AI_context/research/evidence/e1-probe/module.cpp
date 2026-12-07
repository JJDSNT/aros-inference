#include <vector>
extern "C" {
#include <aros/debug.h>
#include <exec/types.h>
}

class RuntimeProbe
{
public:
    RuntimeProbe() : values(1, 42) { bug("e1probe C++ ctor\n"); }
    ~RuntimeProbe() { bug("e1probe C++ dtor\n"); }
    std::vector<int> values;
};

static RuntimeProbe runtime;

#ifdef PROBE_NCNN
int run_mnist(const char *, const char *);
#endif

extern "C" LONG ProbeRun(const char *param, const char *weights)
{
    if (runtime.values.size() != 1 || runtime.values[0] != 42)
        return 10;
#ifdef PROBE_NCNN
    return run_mnist(param, weights);
#else
    (void)param;
    (void)weights;
    return 0;
#endif
}
