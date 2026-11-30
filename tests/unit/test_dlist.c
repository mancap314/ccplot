/* SPDX-License-Identifier: MIT */
#include "draw/dlist.h"
#include "raster/shapes.h"
#include "test.h"

#include <math.h>
#include <string.h>

/* The same drawing, made of every recorded kind of call. */
static void scene(CcCanvas *cv, cc_fontset *fs)
{
    cc_canvas_clear(cv, cc_rgba8(250, 250, 250, 255));
    CcPath p;
    cc_path_init(&p);
    cc_path_rect(&p, 10, 10, 60, 40);
    cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, cc_rgba8(200, 30, 30, 180));
    cc_canvas_save(cv);
    cc_canvas_clip_rect(cv, 20, 0, 90, 70);
    cc_canvas_translate(cv, 50, 40);
    cc_canvas_rotate_deg(cv, 30);
    cc_path_reset(&p);
    cc_path_circle(&p, 0, 0, 25);
    cc_stroke_style st = cc_stroke_style_default(3);
    cc_stroke_set_linetype(&st, "dashed");
    cc_canvas_stroke_path(cv, &p, &st, cc_rgba8(20, 20, 160, 255));
    cc_canvas_restore(cv);
    cc_canvas_point(cv, 21, 80, 60, 8, 1, cc_rgba8(0, 0, 0, 255), cc_rgba8(0, 200, 0, 255));
    cc_canvas_text(cv, fs, CC_FACE_PLAIN, 14, 1.2, "Text\nlines", 60, 80, 0.5, 0.5, 15, cc_rgba8(0, 0, 0, 255));
    cc_path_free(&p);
}

static void test_replay_is_identical(void)
{
    cc_fontset *fs = cc_fontset_new();
    REQUIRE(fs != NULL);
    CcCanvas *direct = cc_canvas_new(120, 100);
    REQUIRE(direct != NULL);
    scene(direct, fs);

    cc_dlist dl;
    cc_dlist_init(&dl, 120, 100);
    CcCanvas *rec = cc_canvas_new_recorder(&dl);
    REQUIRE(rec != NULL);
    CHECK(rec->px == NULL);
    scene(rec, fs);
    cc_canvas_free(rec);
    CHECK_EQ_INT(dl.oom, 0);

    /* the calls kept their kinds: text and the point whole */
    int kinds[16] = { 0 };
    for (int i = 0; i < dl.nops; i++) kinds[dl.ops[i].kind]++;
    CHECK_EQ_INT(kinds[CC_DL_CLEAR], 1);
    CHECK_EQ_INT(kinds[CC_DL_TEXT], 1);
    CHECK_EQ_INT(kinds[CC_DL_FILL], 1);
    CHECK_EQ_INT(kinds[CC_DL_STROKE], 1);
    CHECK_EQ_INT(kinds[CC_DL_POINT], 1);
    CHECK_EQ_INT(kinds[CC_DL_CLIP], 1);
    CHECK_EQ_INT(kinds[CC_DL_SAVE], kinds[CC_DL_RESTORE]);
    for (int i = 0; i < dl.nops; i++)
        if (dl.ops[i].kind == CC_DL_TEXT) {
            CHECK_STR_EQ(cc_dl_str(&dl, &dl.ops[i]), "Text\nlines");
            CHECK_NEAR(dl.ops[i].angle, 15, 0);
        }

    /* a point expands to its fill and border */
    for (int i = 0; i < dl.nops; i++)
        if (dl.ops[i].kind == CC_DL_POINT) {
            cc_dlist pts;
            cc_dlist_init(&pts, 120, 100);
            cc_dl_point_expand(&dl.ops[i], &pts);
            CHECK_EQ_INT(pts.nops, 2);
            CHECK(pts.nops == 2 && pts.ops[0].kind == CC_DL_FILL && pts.ops[1].kind == CC_DL_STROKE);
            cc_dlist_free(&pts);
        }

    CcCanvas *replayed = cc_canvas_new(120, 100);
    REQUIRE(replayed != NULL);
    cc_dlist_replay(&dl, replayed, fs);
    CHECK(memcmp(direct->px, replayed->px, sizeof(float) * 4 * 120 * 100) == 0);

    cc_canvas_free(direct);
    cc_canvas_free(replayed);
    cc_dlist_free(&dl);
    cc_fontset_free(fs);
}

/* Empty paths and strings are not recorded; a recorder needs a size. */
static void test_edge_cases(void)
{
    cc_dlist dl;
    cc_dlist_init(&dl, 10, 10);
    CcPath p;
    cc_path_init(&p);
    cc_dl_fill(&dl, &p, CC_FILL_NONZERO, cc_rgba8(0, 0, 0, 255));
    cc_dl_text(&dl, CC_FACE_PLAIN, 10, 1, NULL, 0, 0, 0, 0, 0, cc_rgba8(0, 0, 0, 255));
    CHECK_EQ_INT(dl.nops, 0);
    /* many ops grow the arenas */
    cc_path_rect(&p, 0, 0, 1, 1);
    for (int i = 0; i < 5000; i++) cc_dl_fill(&dl, &p, CC_FILL_NONZERO, cc_rgba8(0, 0, 0, 255));
    CHECK_EQ_INT(dl.nops, 5000);
    CHECK_EQ_INT(dl.nverbs, 5000 * p.nverbs);
    CcPath v = cc_dl_path(&dl, &dl.ops[4999]);
    CHECK_EQ_INT(v.npts, p.npts);
    CHECK_NEAR(v.pts[2].x, p.pts[2].x, 0);
    cc_path_free(&p);
    cc_dlist_free(&dl);
    cc_dlist_init(&dl, 0, 0);
    CHECK(cc_canvas_new_recorder(&dl) == NULL);
}

TEST_MAIN(TEST_CASE(test_replay_is_identical),
          TEST_CASE(test_edge_cases))
