/* Headless test of the character figures (unity_character.inc.h, sm64unity_figures): each character's drawn where the
 * host puts it, tagged 4, as tall as it's asked to be, whatever its real size; what Mario holds stays his; hidden,
 * gone. With -heights, prints each one's natural height for UNITY_CHARACTER_HEIGHTS. Run by run_room_objects_test.sh
 * (TEST=figures_test). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "sm64.h"
#include "types.h"
#include "game/level_update.h"
#include "game/area.h"
#include "game/object_list_processor.h"
#include "pc/cliopts.h"

int sm64unity_init(const char *);
int sm64unity_tick(uint16_t, int8_t, int8_t);
int sm64unity_stage(void);
void sm64unity_cursor(int, float, float);
void sm64unity_mr_geometry(int);
void sm64unity_join_batches(int);
const int *sm64unity_tags(void);
struct UnityBatch { uint32_t a; int first, floats, triangles; uint32_t d, e; int f[4]; int g[4], h[4]; int i[6]; };
const struct UnityBatch *sm64unity_batches(int *);
const float *sm64unity_vertices(int *);
const float *sm64unity_projections(void);
const float *sm64unity_camera(void);
int sm64unity_render_current(void);
int sm64unity_character_count(void);
const char *sm64unity_character_name(int);
void sm64unity_figures(const float *, int);

static int failures;
#define CHECK(c, ...) do { if (c) printf("  ok   " __VA_ARGS__); else { printf("  FAIL " __VA_ARGS__); failures++; } printf("\n"); } while (0)

static void tick(uint16_t b, int8_t x, int8_t y) { sm64unity_tick(b, x, y); sm64unity_render_current(); }
static void ticks(int n) { for (int i = 0; i < n; i++) tick(0, 0, 0); }

/* A 4x4's inverse (row-major), by Gauss-Jordan */
static void invert(const float *m, float *out) {
    float a[4][8];
    for (int r = 0; r < 4; r++) for (int c = 0; c < 8; c++) a[r][c] = c < 4 ? m[r * 4 + c] : (c - 4 == r);
    for (int c = 0; c < 4; c++) {
        int best = c;
        for (int r = c + 1; r < 4; r++) if (fabsf(a[r][c]) > fabsf(a[best][c])) best = r;
        for (int k = 0; k < 8; k++) { float t = a[c][k]; a[c][k] = a[best][k]; a[best][k] = t; }
        float d = a[c][c];
        for (int k = 0; k < 8; k++) a[c][k] /= d;
        for (int r = 0; r < 4; r++) if (r != c) { float f = a[r][c]; for (int k = 0; k < 8; k++) a[r][k] -= f * a[c][k]; }
    }
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) out[r * 4 + c] = a[r][c + 4];
}
/* v (a row) times m */
static void times(const float *v, const float *m, float *out) {
    for (int c = 0; c < 4; c++) out[c] = v[0] * m[c] + v[1] * m[4 + c] + v[2] * m[8 + c] + v[3] * m[12 + c];
}

/* The last frame's draws tagged t: triangles, and their height (the vertices' y, min to max) */
static int tagged(int t, float *lo, float *hi) {
    int n, nf, sum = 0;
    const struct UnityBatch *b = sm64unity_batches(&n);
    const float *v = sm64unity_vertices(&nf);
    const int *tags = sm64unity_tags();
    const float *projections = sm64unity_projections();
    float unview[16];
    invert(sm64unity_camera(), unview);
    *lo = 1e9f; *hi = -1e9f;
    for (int i = 0; i < n; i++) {
        if (tags[i] != t || b[i].triangles <= 0) continue;
        sum += b[i].triangles;
        int stride = b[i].floats / (b[i].triangles * 3);
        float unproject[16];
        invert(projections + i * 16, unproject);
        for (int k = 0; k < b[i].triangles * 3; k++) {
            /* (clip space, back to the world: through the projection it was drawn with, then the camera) */
            float view[4], world[4];
            times(v + b[i].first + k * stride, unproject, view);
            for (int j = 0; j < 4; j++) view[j] /= view[3];
            times(view, unview, world);
            float y = world[1] / world[3];
            if (y < *lo) *lo = y;
            if (y > *hi) *hi = y;
        }
    }
    return sum;
}

int main(int argc, char **argv) {
    int heights = argc > 2 && !strcmp(argv[2], "-heights");
    gCLIOpts.SkipIntro = 1;
    if (!sm64unity_init(argc > 1 ? argv[1] : ".")) { printf("init failed\n"); return 1; }
    sm64unity_mr_geometry(1);
    sm64unity_join_batches(0);
    for (int i = 0; i < 2000 && sm64unity_stage() != 2; i++) tick(i % 20 < 2 ? START_BUTTON : 0, 0, 0);
    for (int i = 0; i < 2000 && (sm64unity_stage() != 3 || !gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS); i++) {
        sm64unity_cursor(1, 62, 77);
        tick(i % 20 < 2 ? A_BUTTON : 0, 0, 0);
    }
    sm64unity_cursor(0, 0, 0);
    if (!gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS) { printf("never got into Castle Grounds\n"); return 1; }
    ticks(100);

    float lo, hi;
    CHECK(tagged(4, &lo, &hi) == 0, "no figures to begin with");
    int count = sm64unity_character_count();
    float x = gMarioState->pos[0] + 400, y = gMarioState->pos[1] + 2000, z = gMarioState->pos[2];
    float feet[64];
    if (heights) printf("#define UNITY_CHARACTER_HEIGHTS");
    for (int c = 0; c < count; c++) {
        float pose[6] = { (float) c, x, y, z, 0.5f, 160 };
        sm64unity_figures(pose, 1);
        ticks(4);
        int n = tagged(4, &lo, &hi);
        float h = hi - lo;
        if (heights) {
            feet[c] = (lo - y) / h;  /* (how far below its origin its feet are, a fraction of its height) */
            printf("%s%.0f", c ? ", " : " ", h);
            continue;
        }
        printf("%s:\n", sm64unity_character_name(c));
        CHECK(n > 0, "drawn, tagged 4 (%d triangles)", n);
        CHECK(fabsf(h - 160) < 160 * 0.08f, "as tall as asked (%.0f, want 160)", h);
        int hops = !strcmp(sm64unity_character_name(c), "Mips");
        CHECK(hops || (lo > y - 40 && lo < y + 40), "standing where it's put (feet at %.0f, want %.0f)", lo, y);
        pose[5] = 80;
        sm64unity_figures(pose, 1);
        ticks(2);
        tagged(4, &lo, &hi);
        CHECK(hops || fabsf(hi - lo - 80) < 80 * 0.08f, "and half as tall (%.0f)", hi - lo);
    }
    if (heights) {
        printf("\n#define UNITY_CHARACTER_FEET");
        for (int c = 0; c < count; c++) printf("%s%.2ff", c ? ", " : " ", -feet[c]);
        printf("\n");
        return 0;
    }

    printf("All at once:\n");
    float all[40 * 6];
    for (int c = 0; c < count; c++) {
        float *p = all + c * 6;
        p[0] = c; p[1] = x + c * 100; p[2] = y; p[3] = z; p[4] = 0; p[5] = 100;
    }
    sm64unity_figures(all, count);
    ticks(4);
    int n = tagged(4, &lo, &hi);
    CHECK(n > 0, "drawn (%d triangles)", n);
    printf("Hidden:\n");
    sm64unity_figures(NULL, 0);
    ticks(4);
    CHECK(tagged(4, &lo, &hi) == 0, "gone");
    float body1;
    CHECK(tagged(1, &lo, &body1) > 0, "Mario still drawn");

    printf("%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures != 0;
}
