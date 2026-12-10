/* Exercise C++ runtime services used by the native ORT platform layer. */
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <pthread.h>
#include <thread>

static void check_threads()
{
    std::mutex mutex;
    std::condition_variable signal;
    bool done = false;
    std::thread task([&] {
        std::lock_guard<std::mutex> lock(mutex);
        done = true;
        signal.notify_one();
    });
    {
        std::unique_lock<std::mutex> lock(mutex);
        signal.wait(lock, [&] { return done; });
    }
    task.join();
    std::puts("std::thread joined after condition_variable notification");
    std::fflush(stdout);
}

static void marker(const char* message)
{
    std::puts(message);
    std::fflush(stdout);
}

struct UnwindMarker {
    bool& destroyed;
    ~UnwindMarker() { destroyed = true; }
};

[[gnu::noinline]] static void throw_across_frame(bool& destroyed)
{
    UnwindMarker cleanup{destroyed};
    throw 17;
}

static int check_exceptions()
{
    bool destroyed = false;
    marker("before throw");
    try {
        throw_across_frame(destroyed);
    } catch (int value) {
        if (value == 17 && destroyed) {
            marker("C++ exception caught and RAII cleanup passed");
            return 0;
        }
    }
    return 1;
}

static int check_condition_destroy()
{
    pthread_cond_t signal;
    std::printf("sizeof pthread_cond_t=%zu std::condition_variable=%zu pthread_mutex_t=%zu std::mutex=%zu\n",
                sizeof(pthread_cond_t), sizeof(std::condition_variable),
                sizeof(pthread_mutex_t), sizeof(std::mutex));
    if (pthread_cond_init(&signal, nullptr) != 0)
        return 1;
    marker("before pthread_cond_destroy on initialized object");
    const int status = pthread_cond_destroy(&signal);
    if (status != 0)
        std::printf("pthread_cond_destroy returned %d\n", status);
    else
        marker("pthread_cond_destroy completed");
    return status != 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && std::strcmp(argv[1], "threads") == 0) {
        check_threads();
        std::puts("Thread and synchronization objects destroyed");
        std::fflush(stdout);
        return 0;
    }
    if (argc == 2 && std::strcmp(argv[1], "exceptions") == 0)
        return check_exceptions();
    if (argc == 2 && std::strcmp(argv[1], "condition-destroy") == 0)
        return check_condition_destroy();
    return 2;
}
