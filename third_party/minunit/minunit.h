#pragma once
/* MinUnit — minimal unit testing for C
 * http://www.jera.com/techinfo/jtns/jtn002.html (public domain) */

#define MU_ASSERT(test, msg) \
    do { if (!(test)) return msg; } while (0)

#define MU_RUN_TEST(test) \
    do { \
        const char *msg = test(); \
        tests_run++; \
        if (msg) { \
            printf("FAIL %s: %s\n", #test, msg); \
            tests_failed++; \
        } else { \
            printf("PASS %s\n", #test); \
        } \
    } while (0)

extern int tests_run;
extern int tests_failed;
