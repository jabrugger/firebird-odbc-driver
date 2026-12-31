#include <gtest/gtest.h>
#include <cstdlib>
#ifdef __linux__
#include <thread>
#endif

// Main entry point for tests
int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
#ifdef __linux__
    // The embedded engine of Firebird 3.0.15 reads /proc/self/maps for every check of the
    // stack, but only on the main thread: creating a database there takes seconds.
    // https://github.com/FirebirdSQL/firebird/issues/9543
    int result = 1;
    std::thread([&] { result = RUN_ALL_TESTS(); }).join();
#else
    int result = RUN_ALL_TESTS();
#endif

#ifndef _WIN32
    // On Linux, the driver's global EnvShare destructor can cause 
    // "double free or corruption" during normal process exit.
    // Use _Exit() to skip static destructors and avoid the crash.
    // This is safe because GTest has already flushed all output.
    _Exit(result);
#endif

    return result;
}
