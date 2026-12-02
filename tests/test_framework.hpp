#pragma once

#include <cstdio>

namespace testfw {

inline int g_checks = 0;
inline int g_failures = 0;

inline void check(bool condition, const char* expression, const char* file, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
    }
}

inline int summary() {
    std::fprintf(stderr, "%d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

} // namespace testfw

#define CHECK(expression) ::testfw::check((expression), #expression, __FILE__, __LINE__)
