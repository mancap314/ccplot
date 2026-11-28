/*
 * Minimal, dependency-free test runner for ccplot.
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
#ifndef CCPLOT_TEST_H
#define CCPLOT_TEST_H

#include <math.h>
#include <stdio.h>
#include <string.h>

static int cct_failures;      /* failed checks in the whole run   */
static int cct_checks;        /* executed checks in the whole run */
static const char *cct_name;  /* name of the running test case    */

#define CCT_FAIL_(...)                                                         \
    do {                                                                       \
        cct_failures++;                                                        \
        fprintf(stderr, "%s:%d: [%s] ", __FILE__, __LINE__, cct_name);         \
        fprintf(stderr, __VA_ARGS__);                                          \
        fputc('\n', stderr);                                                   \
    } while (0)

/* Non-fatal checks: record the failure and continue. */
#define CHECK(cond)                                                            \
    do {                                                                       \
        cct_checks++;                                                          \
        if (!(cond)) CCT_FAIL_("CHECK failed: %s", #cond);                     \
    } while (0)

#define CHECK_EQ_INT(a, b)                                                     \
    do {                                                                       \
        long long cct_a_ = (long long)(a), cct_b_ = (long long)(b);            \
        cct_checks++;                                                          \
        if (cct_a_ != cct_b_)                                                  \
            CCT_FAIL_("CHECK_EQ_INT(%s, %s): %lld != %lld", #a, #b, cct_a_,    \
                      cct_b_);                                                 \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                  \
    do {                                                                       \
        double cct_a_ = (double)(a), cct_b_ = (double)(b);                     \
        cct_checks++;                                                          \
        if (!(fabs(cct_a_ - cct_b_) <= (double)(eps)))                         \
            CCT_FAIL_("CHECK_NEAR(%s, %s, %s): %.17g vs %.17g", #a, #b, #eps,  \
                      cct_a_, cct_b_);                                         \
    } while (0)

#define CHECK_STR_EQ(a, b)                                                     \
    do {                                                                       \
        const char *cct_a_ = (a), *cct_b_ = (b);                               \
        cct_checks++;                                                          \
        if (!cct_a_ || !cct_b_ || strcmp(cct_a_, cct_b_) != 0)                 \
            CCT_FAIL_("CHECK_STR_EQ(%s, %s): \"%s\" != \"%s\"", #a, #b,        \
                      cct_a_ ? cct_a_ : "(null)", cct_b_ ? cct_b_ : "(null)"); \
    } while (0)

/* Fatal check: on failure, abort the current test case (test fns return void). */
#define REQUIRE(cond)                                                          \
    do {                                                                       \
        cct_checks++;                                                          \
        if (!(cond)) {                                                         \
            CCT_FAIL_("REQUIRE failed: %s", #cond);                            \
            return;                                                            \
        }                                                                      \
    } while (0)

typedef struct {
    const char *name;
    void (*fn)(void);
} cct_case;

#define TEST_CASE(fn) { #fn, fn }

static int cct_run(const cct_case *cases, size_t n, int argc, char **argv)
{
    const char *filter = argc > 1 ? argv[1] : NULL;
    int ran = 0, failed = 0;
    for (size_t i = 0; i < n; i++) {
        if (filter && !strstr(cases[i].name, filter)) continue;
        int before = cct_failures;
        cct_name = cases[i].name;
        cases[i].fn();
        ran++;
        if (cct_failures != before) {
            failed++;
            printf("[FAIL] %s\n", cases[i].name);
        } else {
            printf("[ OK ] %s\n", cases[i].name);
        }
    }
    printf("%d/%d test cases passed, %d checks, %d failed checks\n",
           ran - failed, ran, cct_checks, cct_failures);
    if (ran == 0) {
        fprintf(stderr, "no test case matched\n");
        return 1;
    }
    return failed ? 1 : 0;
}

#define TEST_MAIN(...)                                                         \
    int main(int argc, char **argv)                                            \
    {                                                                          \
        static const cct_case cct_cases[] = { __VA_ARGS__ };                   \
        return cct_run(cct_cases, sizeof cct_cases / sizeof cct_cases[0],      \
                       argc, argv);                                            \
    }

#endif /* CCPLOT_TEST_H */
