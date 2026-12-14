/* Minimal host test helpers: no external dependency. */
#ifndef SENTINEL_TEST_UTIL_H
#define SENTINEL_TEST_UTIL_H

#include <stdio.h>

static int test_failures;

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__,   \
                    #cond);                                                    \
            test_failures++;                                                   \
        }                                                                      \
    } while (0)

#define CHECK_EQ(a, b) CHECK((a) == (b))

#define RUN(test)                                                              \
    do {                                                                       \
        int before = test_failures;                                            \
        test();                                                                \
        printf("%s %s\n", test_failures == before ? "ok  " : "FAIL", #test);   \
    } while (0)

#endif
