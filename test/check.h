// A test program: CHECKs, then `return done();`. 77 is "skipped" (CMake's SKIP_RETURN_CODE).
#pragma once

#include <cstdio>

inline int g_failures = 0;
#define CHECK(c)                                                   \
    do {                                                           \
        if (!(c)) {                                                \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            ++g_failures;                                          \
        }                                                          \
    } while (0)
inline int done()
{
    std::printf("%s (%d failure(s))\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
constexpr int kSkipped = 77;
