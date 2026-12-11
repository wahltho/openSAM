#pragma once
#include <cstdio>
#include <cstdlib>
inline void check(bool passed, const char* message) {
    if (!passed) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::abort();
    }
}
