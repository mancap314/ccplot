/*
 * 3D plots (Phase 13): the z position scale, coord_3d()'s projection and
 * drawing.
 * SPDX-License-Identifier: MIT
 */
#include "cyplot.h"
#include "grammar/build.h"
#include "grammar/plot.h"
#include "test.h"

#include <math.h>
#include <string.h>

/* The z scale of `pz` must match the y scale of `py` (same data, same
 * settings): range, view range, breaks and labels. */
static void same_as_y(Plot *pz, Plot *py)
{
    cy_built bz, by;
    char err[200];
    REQUIRE(cy_build(pz->impl_, &bz, err, sizeof err) == 0);
    REQUIRE(cy_build(py->impl_, &by, err, sizeof err) == 0);
    CHECK(bz.has_z);
    CHECK_NEAR(bz.zs.range[0], by.ys[0].range[0], 1e-12);
    CHECK_NEAR(bz.zs.range[1], by.ys[0].range[1], 1e-12);
    CHECK_NEAR(bz.zr[0], by.yr[0][0], 1e-12);
    CHECK_NEAR(bz.zr[1], by.yr[0][1], 1e-12);
    CHECK_EQ_INT(bz.zb.n, by.yb[0].n);
    for (int i = 0; i < bz.zb.n && i < by.yb[0].n; i++) {
        CHECK_NEAR(bz.zb.pos[i], by.yb[0].pos[i], 1e-12);
        CHECK_STR_EQ(bz.zb.label[i], by.yb[0].label[i]);
    }
    cy_built_free(&bz);
    cy_built_free(&by);
    cyplot_free(pz);
    cyplot_free(py);
}

static void test_z_scale(void)
{
    cyplot_clear_error();
    {
        /* separate statements: two chains in one call's arguments may
         * interleave (the current plot is a stack) */
        Plot *pz = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->$$;
        Plot *py = cyplot(mtcars, aes("wt", "qsec"))->geom_point()->$$;
        same_as_y(pz, py);
    }
    {
        Plot *pz = cyplot(mtcars, aes("wt", "mpg", .z = "hp"))->geom_point()
                  ->scale_z_continuous(.transform = "log10", .breaks = cy_c(60, 100, 200, 300))->$$;
        Plot *py = cyplot(mtcars, aes("wt", "hp"))->geom_point()
                  ->scale_y_continuous(.transform = "log10", .breaks = cy_c(60, 100, 200, 300))->$$;
        same_as_y(pz, py);
    }
    {
        Plot *pz = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->zlim(10, 30)->$$;
        Plot *py = cyplot(mtcars, aes("wt", "qsec"))->geom_point()->scale_y_continuous(.limits = { 10, 30 })->$$;
        same_as_y(pz, py);
    }
    {
        Plot *pz = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()
                  ->scale_z_continuous(.labels = cy_s("a", "b", "c", "d"), .breaks = cy_c(16, 18, 20, 22))->$$;
        Plot *py = cyplot(mtcars, aes("wt", "qsec"))->geom_point()
                  ->scale_y_continuous(.labels = cy_s("a", "b", "c", "d"), .breaks = cy_c(16, 18, 20, 22))->$$;
        same_as_y(pz, py);
    }

    /* the title: scale name, then labs(.z), then the mapping */
    Plot *p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->$$;
    cy_built b;
    char err[200];
    REQUIRE(cy_build(p->impl_, &b, err, sizeof err) == 0);
    CHECK_STR_EQ(b.title[CY_A_Z], "qsec");
    cy_built_free(&b);
    $(p)->labs(.z = "seconds");
    CHECK_STR_EQ(p->impl_->aes_label[CY_A_Z], "seconds");
    $(p)->scale_z_continuous(.name = "quarter mile");
    CHECK_STR_EQ(p->impl_->scale_name[2], "quarter mile");
    cyplot_free(p);

    /* no z mapped: no z scale */
    p = cyplot(mtcars, aes("wt", "mpg"))->geom_point()->$$;
    REQUIRE(cy_build(p->impl_, &b, err, sizeof err) == 0);
    CHECK(!b.has_z);
    cy_built_free(&b);
    cyplot_free(p);

    /* errors name the call and the argument */
    p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()
            ->scale_z_continuous(.sec_axis = dup_axis())->$$;
    CHECK(strstr(cyplot_last_error(), "scale_z_continuous(.sec_axis)") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
    p = cyplot(mtcars, aes("wt", "mpg", .z = "qsec"))->geom_point()->scale_z_continuous(.transform = "cube")->$$;
    CHECK(strstr(cyplot_last_error(), "scale_z_continuous(.transform)") != NULL);
    cyplot_free(p);
    cyplot_clear_error();
}

TEST_MAIN(TEST_CASE(test_z_scale))
