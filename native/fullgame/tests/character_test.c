/* Headless test of playing as another character (unity_character.inc.h): each one drawn in Mario's place (his draws
 * its, none of his own), with its shadow, through idling, walking, running, jumping and falling; each jump as high
 * as its build says; Mario as he was. Run by run_room_objects_test.sh (TEST=character_test). */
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
#include "pc/unity_options.h"

int sm64unity_init(const char *);
int sm64unity_tick(uint16_t, int8_t, int8_t);
int sm64unity_stage(void);
void sm64unity_cursor(int, float, float);
void sm64unity_mr_geometry(int);
const int *sm64unity_tags(void);
struct UnityBatch { uint32_t a; int b, c, triangles; uint32_t d, e; int f[4]; int g[4], h[4]; int i[6]; };
const struct UnityBatch *sm64unity_batches(int *);
int sm64unity_render_current(void);
int sm64unity_character(int);
int sm64unity_character_count(void);
const char *sm64unity_character_name(int);

static int failures;
#define CHECK(c, ...) do { if (c) printf("  ok   " __VA_ARGS__); else { printf("  FAIL " __VA_ARGS__); failures++; } printf("\n"); } while (0)

static void tick(uint16_t b, int8_t x, int8_t y) { sm64unity_tick(b, x, y); sm64unity_render_current(); }
static void ticks(int n) { for (int i = 0; i < n; i++) tick(0, 0, 0); }

/* The last frame's draws tagged t: how many triangles */
static int tagged(int t) {
    int n, sum = 0;
    const struct UnityBatch *b = sm64unity_batches(&n);
    const int *tags = sm64unity_tags();
    for (int i = 0; i < n; i++) if (tags[i] == t) sum += b[i].triangles;
    return sum;
}

/* A standing jump's height */
static float jump_height(void) {
    ticks(40);
    float from = gMarioState->pos[1], top = from;
    tick(A_BUTTON, 0, 0);
    for (int i = 0; i < 90; i++) {
        tick(i < 60 ? A_BUTTON : 0, 0, 0);  // (A held: a full jump)
        if (gMarioState->pos[1] > top) top = gMarioState->pos[1];
    }
    ticks(30);
    return top - from;
}

/* Each step drawn: Mario's draws are all the character's, its shadow among them */
static int drawn_through(const char *what, int steps, uint16_t b, int8_t x, int8_t y, int mario) {
    int worst = 1;
    for (int i = 0; i < steps; i++) {
        tick(b, x, y);
        int body = tagged(1), shadow = tagged(2);
        if (body <= 0 || shadow <= 0 || (mario > 0 && body == mario)) worst = 0;
    }
    CHECK(worst, "%s: drawn as it, with its shadow", what);
    return worst;
}

int main(int argc, char **argv) {
    gCLIOpts.SkipIntro = 1;
    if (!sm64unity_init(argc > 1 ? argv[1] : ".")) { printf("init failed\n"); return 1; }
    sm64unity_mr_geometry(1);
    for (int i = 0; i < 2000 && sm64unity_stage() != 2; i++) tick(i % 20 < 2 ? START_BUTTON : 0, 0, 0);
    for (int i = 0; i < 2000 && (sm64unity_stage() != 3 || !gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS); i++) {
        sm64unity_cursor(1, 62, 77);
        tick(i % 20 < 2 ? A_BUTTON : 0, 0, 0);
    }
    sm64unity_cursor(0, 0, 0);
    if (!gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS) { printf("never got into Castle Grounds\n"); return 1; }
    ticks(200);

    int count = sm64unity_character_count();
    printf("%d characters\n", count);
    CHECK(count > 1 && !strcmp(sm64unity_character_name(0), "Mario"), "Mario first, then the others");
    CHECK(sm64unity_character(0) == 0, "Mario chosen");
    ticks(10);
    int mario = tagged(1);
    CHECK(mario > 0 && tagged(2) > 0, "Mario drawn (%d triangles), with his shadow", mario);
    float marioJump = jump_height();
    printf("Mario jumps %.0f\n", marioJump);
    float jumps[] = { 1.f, 0.4f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.25f, 0.6f, 0.6f, 0.8f, 0.5f, 0.5f, 0.5f, 0.5f, 0.9f, 0.9f, 1.2f, 0.9f, 0.6f, 0.4f, 0.4f, 0.7f, 0.4f, 0.3f, 0.3f, 0.6f, 0.5f };

    for (int c = 1; c < count; c++) {
        printf("%s:\n", sm64unity_character_name(c));
        CHECK(sm64unity_character(c) == c, "chosen");
        CHECK(gUnityOptions[UNITY_OPT_CHARACTER] == (unsigned) c, "kept with the options");
        ticks(5);
        drawn_through("idle", 30, 0, 0, 0, mario);
        drawn_through("walking", 40, 0, 0, 40, mario);
        drawn_through("running", 40, 0, 0, 127, mario);
        ticks(30);
        drawn_through("jumping and falling", 50, A_BUTTON, 0, 0, mario);
        ticks(40);
        float h = jump_height();
        if (c < (int) (sizeof(jumps) / sizeof(jumps[0]))) {
            float want = marioJump * jumps[c];
            CHECK(fabsf(h - want) < want * 0.06f + 4.f, "jumps %.0f, %.0f%% of Mario's (want %.0f%%)", h, 100 * h / marioJump, 100 * jumps[c]);
        }
    }

    printf("Mario again:\n");
    sm64unity_character(0);
    ticks(10);
    CHECK(tagged(1) > 0, "drawn as himself (%d triangles)", tagged(1));
    float again = jump_height();
    CHECK(fabsf(again - marioJump) < 1.f, "jumps as high as before (%.0f)", again);
    CHECK(sm64unity_character(count) == 0 && sm64unity_character(-1) == 0, "no such character: left as it was");

    printf("%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures != 0;
}
