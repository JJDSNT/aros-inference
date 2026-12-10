/* Exercise C++ runtime services used by the native ORT platform layer. */
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <stdexcept>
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

static int check_exceptions()
{
    try {
        throw std::runtime_error("platform probe");
    } catch (const std::runtime_error&) {
        std::puts("C++ exception caught");
        std::fflush(stdout);
        return 0;
    }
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
    return 2;
}
