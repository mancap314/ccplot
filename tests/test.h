/*
 * Minimal, dependency-free test runner for cyplot.
 * SPDX-License-Identifier: MIT
 *
 * One executable per test file:
 *
 *     #include "test.h"
 *     static void test_add(void) { CHECK_EQ_INT(1 + 1, 2); }
 *     TEST_MAIN(TEST_CASE(test_add))
 *
 * Run `./test_x [substring]` to run only the cases whose name contains substring.
 */
#ifndef CYPLOT_TEST_H
#define CYPLOT_TEST_H

#include <math.h>
#include <stdio.h>
#include <string.h>

static int cyt_failures;      /* failed checks in the whole run   */
static int cyt_checks;        /* executed checks in the whole run */
static const char *cyt_name;  /* name of the running test case    */

#define CYT_FAIL_(...)                                                         \
    do {                                                                       \
        cyt_failures++;                                                        \
        fprintf(stderr, "%s:%d: [%s] ", __FILE__, __LINE__, cyt_name);         \
        fprintf(stderr, __VA_ARGS__);                                          \
        fputc('\n', stderr);                                                   \
    } while (0)

/* Non-fatal checks: record the failure and continue. */
#define CHECK(cond)                                                            \
    do {                                                                       \
        cyt_checks++;                                                          \
        if (!(cond)) CYT_FAIL_("CHECK failed: %s", #cond);                     \
    } while (0)

#define CHECK_EQ_INT(a, b)                                                     \
    do {                                                                       \
        long long cyt_a_ = (long long)(a), cyt_b_ = (long long)(b);            \
        cyt_checks++;                                                          \
        if (cyt_a_ != cyt_b_)                                                  \
            CYT_FAIL_("CHECK_EQ_INT(%s, %s): %lld != %lld", #a, #b, cyt_a_,    \
                      cyt_b_);                                                 \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                  \
    do {                                                                       \
        double cyt_a_ = (double)(a), cyt_b_ = (double)(b);                     \
        cyt_checks++;                                                          \
        if (!(fabs(cyt_a_ - cyt_b_) <= (double)(eps)))                         \
            CYT_FAIL_("CHECK_NEAR(%s, %s, %s): %.17g vs %.17g", #a, #b, #eps,  \
                      cyt_a_, cyt_b_);                                         \
    } while (0)

#define CHECK_STR_EQ(a, b)                                                     \
    do {                                                                       \
        const char *cyt_a_ = (a), *cyt_b_ = (b);                               \
        cyt_checks++;                                                          \
        if (!cyt_a_ || !cyt_b_ || strcmp(cyt_a_, cyt_b_) != 0)                 \
            CYT_FAIL_("CHECK_STR_EQ(%s, %s): \"%s\" != \"%s\"", #a, #b,        \
                      cyt_a_ ? cyt_a_ : "(null)", cyt_b_ ? cyt_b_ : "(null)"); \
    } while (0)

/* Fatal check: on failure, abort the current test case (test fns return void). */
#define REQUIRE(cond)                                                          \
    do {                                                                       \
        cyt_checks++;                                                          \
        if (!(cond)) {                                                         \
            CYT_FAIL_("REQUIRE failed: %s", #cond);                            \
            return;                                                            \
        }                                                                      \
    } while (0)

typedef struct {
    const char *name;
    void (*fn)(void);
} cyt_case;

#define TEST_CASE(fn) { #fn, fn }

static int cyt_run(const cyt_case *cases, size_t n, int argc, char **argv)
{
    const char *filter = argc > 1 ? argv[1] : NULL;
    int ran = 0, failed = 0;
    for (size_t i = 0; i < n; i++) {
        if (filter && !strstr(cases[i].name, filter)) continue;
        int before = cyt_failures;
        cyt_name = cases[i].name;
        cases[i].fn();
        ran++;
        if (cyt_failures != before) {
            failed++;
            printf("[FAIL] %s\n", cases[i].name);
        } else {
            printf("[ OK ] %s\n", cases[i].name);
        }
    }
    printf("%d/%d test cases passed, %d checks, %d failed checks\n",
           ran - failed, ran, cyt_checks, cyt_failures);
    if (ran == 0) {
        fprintf(stderr, "no test case matched\n");
        return 1;
    }
    return failed ? 1 : 0;
}

#define TEST_MAIN(...)                                                         \
    int main(int argc, char **argv)                                            \
    {                                                                          \
        static const cyt_case cyt_cases[] = { __VA_ARGS__ };                   \
        return cyt_run(cyt_cases, sizeof cyt_cases / sizeof cyt_cases[0],      \
                       argc, argv);                                            \
    }

#endif /* CYPLOT_TEST_H */
