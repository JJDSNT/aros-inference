#include <cstddef>

extern "C" {
#include <aros/debug.h>
#include <aros/symbolsets.h>
#include <exec/types.h>

extern const unsigned char __eh_frame_start[];
void __register_frame_info(const void *, void *);
void *__deregister_frame_info(const void *);
int e4_runtime_probe_main(int argc, char **argv);
}

namespace __gnu_cxx {
void __freeres();
}

namespace {
alignas(void *) unsigned char registration[64];

struct UnwindRegistration {
    UnwindRegistration() { __register_frame_info(__eh_frame_start, registration); }
    ~UnwindRegistration() { __deregister_frame_info(__eh_frame_start); }
} registration_scope;
}

extern "C" {
#ifdef E4_MODULE_EXIT_CONTROL
static void (*exit_handlers[128])();
static unsigned exit_count;

int __wrap_atexit(void (*handler)())
{
    if (exit_count == sizeof(exit_handlers) / sizeof(exit_handlers[0]))
        return -1;
    exit_handlers[exit_count++] = handler;
    return 0;
}

static int release_module_handlers(struct Library *)
{
    bug("E4 MODULE LOCAL EXIT HANDLERS %lu\n", (unsigned long)exit_count);
    while (exit_count)
        exit_handlers[--exit_count]();
    return 1;
}
ADD2EXPUNGELIB(release_module_handlers, 0);
#endif

static int module_init_observer(struct ExecBase *)
{
    bug("E4 MODULE INIT\n");
    return 1;
}
ADD2INIT(module_init_observer, -100);

static int dispose_exception_pool(struct ExecBase *)
{
    bug("E4 MODULE EXIT\n");
    __gnu_cxx::__freeres();
    return 1;
}
ADD2EXIT(dispose_exception_pool, 0);

LONG E4RunProbe(CONST_STRPTR path)
{
    if (!path)
        return 20;
    char name[] = "e4probe";
    char *args[] = {name, const_cast<char *>(reinterpret_cast<const char *>(path)), nullptr};
    return e4_runtime_probe_main(2, args);
}
}
