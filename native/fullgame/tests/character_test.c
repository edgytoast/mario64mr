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
int sm64unity_spawn_near_mario(int);
int unity_marios_extra(struct Object *);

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

/* The last frame's triangles, all of them */
static int all_triangles(void) {
    int n, sum = 0;
    const struct UnityBatch *b = sm64unity_batches(&n);
    for (int i = 0; i < n; i++) sum += b[i].triangles;
    return sum;
}

/* An extra Mario (the chest's, as Mario 128's are) */
static struct Object *extra_mario(void) {
    for (int i = 0; i < OBJECT_POOL_CAPACITY; i++) {
        struct Object *o = &gObjectPool[i];
        if ((o->activeFlags & ACTIVE_FLAG_ACTIVE) && unity_marios_extra(o)) return o;
    }
    return NULL;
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

    /* The extra Marios (the chest's here; Mario 128's on the disc stage) are drawn as the character too: with one beside
     * him, choosing a character changes the frame by twice what it changes his own draws by */
    printf("An extra Mario:\n");
    sm64unity_character(0);
    ticks(10);
    CHECK(sm64unity_spawn_near_mario(10), "taken out of the chest");
    ticks(60);
    struct Object *extra = extra_mario();
    CHECK(extra != NULL, "beside him");
    int marioAll = all_triangles(), marioOwn = tagged(1);
    int goomba = 1, bowser = 0;
    for (int c = 0; c < count; c++) if (!strcmp(sm64unity_character_name(c), "Bowser")) bowser = c;
    for (int k = 0; k < 2; k++) {
        int c = k ? bowser : goomba;
        sm64unity_character(c);
        ticks(10);
        int all = all_triangles(), own = tagged(1);
        int want = 2 * (own - marioOwn);
        CHECK(abs((all - marioAll) - want) <= abs(want) / 20 + 8, "as %s too (the frame changed by %d, his own draws by %d)",
              sm64unity_character_name(c), all - marioAll, own - marioOwn);
    }
    /* (it plays with your controller: it jumps when he does, as high as the character jumps) */
    float marioExtra = 0, goombaExtra = 0;
    for (int k = 0; k < 2 && extra; k++) {
        sm64unity_character(k ? goomba : 0);
        ticks(40);
        float from = extra->oPosY, top = from;
        for (int i = 0; i < 90; i++) {
            tick(i < 60 ? A_BUTTON : 0, 0, 0);
            if (extra->oPosY > top) top = extra->oPosY;
        }
        ticks(30);
        if (k) goombaExtra = top - from; else marioExtra = top - from;
    }
    CHECK(marioExtra > 100 && fabsf(goombaExtra / marioExtra - 0.4f) < 0.06f,
          "it jumps as a Goomba does (%.0f, %.0f as Mario)", goombaExtra, marioExtra);
    sm64unity_character(0);
    ticks(10);
    CHECK(abs(all_triangles() - marioAll) <= 8, "both Mario again (%d, was %d)", all_triangles(), marioAll);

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
