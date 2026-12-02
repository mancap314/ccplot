/* SPDX-License-Identifier: MIT */
#include "cyplot.h"
#include "test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_version_string(void)
{
    char expected[32];
    snprintf(expected, sizeof expected, "%d.%d.%d", CYPLOT_VERSION_MAJOR,
             CYPLOT_VERSION_MINOR, CYPLOT_VERSION_PATCH);
    CHECK_STR_EQ(cyplot_version(), expected);
    CHECK_STR_EQ(cyplot_version(), CYPLOT_VERSION_STRING);
#ifdef CYPLOT_PROJECT_VERSION
    /* the header and CMakeLists.txt give the same version */
    CHECK_STR_EQ(CYPLOT_VERSION_STRING, CYPLOT_PROJECT_VERSION);
#endif
}

static void test_runner_checks(void)
{
    /* Runtime values, so compilers don't flag constant conditions. */
    int two = (int)strlen("ab");
    double tenth = atof("0.1");
    CHECK(two == 2);
    CHECK_EQ_INT(two * 21, 42);
    CHECK_NEAR(tenth + 0.2, 0.3, 1e-12);
    REQUIRE(cyplot_version() != NULL);
}

TEST_MAIN(TEST_CASE(test_version_string), TEST_CASE(test_runner_checks))
