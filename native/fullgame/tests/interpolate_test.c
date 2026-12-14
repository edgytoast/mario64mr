/* Headless test of frames at any moment between two game frames (sm64unity_render_at, interpolate_at.py): with Mario
 * running and the camera following him,
 * - t = 0.5 is the frame the tick drew itself, and t = 1 the one sm64unity_render_current draws;
 * - a tick's t = 1 is the next tick's t = 0 (the motion goes on across ticks, without a step back or ahead), for
 *   Mario and the level (things raising dust, which comes and goes, can't be followed from frame to frame here);
 * - t = 0.25 is halfway between t = 0 and t = 0.5 (the motion is even within a tick);
 * and how long each frame takes to draw, against the tick.
 * Run by run_room_objects_test.sh (TEST=interpolate_test). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <ultra64.h>
#include "sm64.h"
#include "types.h"
#include "game/level_update.h"
#include "game/object_list_processor.h"
#include "pc/cliopts.h"

int sm64unity_init(const char *);
int sm64unity_tick(uint16_t, int8_t, int8_t);
int sm64unity_stage(void);
void sm64unity_cursor(int, float, float);
void sm64unity_mr_geometry(int);
int sm64unity_render_current(void);
int sm64unity_render_at(float);
const float *sm64unity_vertices(int *);
int sm64unity_batch_size(void);
const void *sm64unity_batches(int *);
const int *sm64unity_tags(void);
void sm64unity_join_batches(int);
static int failures;
#define CHECK(c, ...) do { if (c) printf("  ok   " __VA_ARGS__); else { printf("  FAIL " __VA_ARGS__); failures++; } printf("\n"); } while (0)

static void tick(uint16_t b, int8_t y) { sm64unity_tick(b, 0, y); sm64unity_render_current(); }

static int into_castle_grounds(int argc, char **argv) {
    gCLIOpts.SkipIntro = 1;
    if (!sm64unity_init(argc > 1 ? argv[1] : ".")) { printf("init failed\n"); return 0; }
    sm64unity_mr_geometry(1);
    for (int i = 0; i < 2000 && sm64unity_stage() != 2; i++) tick(i % 20 < 2 ? START_BUTTON : 0, 0);
    for (int i = 0; i < 2000 && (sm64unity_stage() != 3 || !gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS); i++) {
        sm64unity_cursor(1, 62, 77);
        tick(i % 20 < 2 ? A_BUTTON : 0, 0);
    }
    sm64unity_cursor(0, 0, 0);
    if (!gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS) { printf("never got into Castle Grounds\n"); return 0; }
    for (int i = 0; i < 200; i++) tick(0, 0);
    return 1;
}

/* The frame's vertices and draws (each draw's shader, tag, first float and floats), copied */
typedef struct { unsigned shader; int tag, first, count; } Draw;
typedef struct { float *v; int n; Draw *draws; int draw_count; } Frame;
static Frame copy_frame(void) {
    int n, size = sm64unity_batch_size(), batches;
    const float *v = sm64unity_vertices(&n);
    const char *b = sm64unity_batches(&batches);
    Frame f = { malloc(sizeof(float) * (n ? n : 1)), n, malloc(sizeof(Draw) * (batches ? batches : 1)), batches };
    memcpy(f.v, v, sizeof(float) * n);
    for (int i = 0; i < batches; i++) {
        memcpy(&f.draws[i].shader, b + i * size, 4);
        memcpy(&f.draws[i].first, b + i * size + 4, 4);
        memcpy(&f.draws[i].count, b + i * size + 8, 4);
        f.draws[i].tag = sm64unity_tags()[i];
    }
    return f;
}
static void free_frame(Frame f) { free(f.v); free(f.draws); }
/* The largest difference between two frames' floats (-1 when they aren't the same frame's: their counts differ) */
static float apart(Frame a, Frame b) {
    if (a.n != b.n) return -1;
    float most = 0;
    for (int i = 0; i < a.n; i++) most = fmaxf(most, fabsf(a.v[i] - b.v[i]));
    return most;
}
/* From one frame to the next, things come and go (Mario's dust, each puff for a few frames): the largest difference
 * between two frames' draws where they are the same draws, which are
 * - Mario's (tag 1), when there are as many of his floats in both;
 * - the draws from the first, as long as they are alike (shader and size), at least half of them: the level, and what's
 *   drawn with it before the first that came or went;
 * -1 for either, if they aren't. */
static float apart_mario(Frame a, Frame b) {
    int na = 0, nb = 0;
    for (int i = 0; i < a.draw_count; i++) if (a.draws[i].tag == 1) na += a.draws[i].count;
    for (int i = 0; i < b.draw_count; i++) if (b.draws[i].tag == 1) nb += b.draws[i].count;
    if (na == 0 || na != nb) return -1;
    float most = 0;
    int i = 0, j = 0;
    for (;;) {
        while (i < a.draw_count && a.draws[i].tag != 1) i++;
        while (j < b.draw_count && b.draws[j].tag != 1) j++;
        if (i >= a.draw_count || j >= b.draw_count) break;
        if (a.draws[i].count != b.draws[j].count) return -1;
        for (int k = 0; k < a.draws[i].count; k++) most = fmaxf(most, fabsf(a.v[a.draws[i].first + k] - b.v[b.draws[j].first + k]));
        i++, j++;
    }
    return most;
}
static float apart_alike(Frame a, Frame b) {
    int n = 0;
    float most = 0;
    while (n < a.draw_count && n < b.draw_count && a.draws[n].shader == b.draws[n].shader && a.draws[n].count == b.draws[n].count) {
        for (int k = 0; k < a.draws[n].count; k++) most = fmaxf(most, fabsf(a.v[a.draws[n].first + k] - b.v[b.draws[n].first + k]));
        n++;
    }
    return n * 2 >= a.draw_count ? most : -1;
}

/* ...and from c's to halfway between a's and b's */
static float off_half(Frame a, Frame b, Frame c) {
    if (a.n != b.n || a.n != c.n) return -1;
    float most = 0;
    for (int i = 0; i < a.n; i++) most = fmaxf(most, fabsf(c.v[i] - (a.v[i] + b.v[i]) / 2));
    return most;
}

static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

int main(int argc, char **argv) {
    if (!into_castle_grounds(argc, argv)) return 1;
    sm64unity_join_batches(0);  /* (each thing its own draw, to find it again in the next frame) */

    int compared = 0, joined = 0, joined_mario = 0, close_mario = 0, close_level = 0, even = 0, same_half = 0, same_one = 0;
    float worst_half = 0, worst_one = 0, worst_join = 0, worst_join_mario = 0, worst_even = 0, motion = 0;
    double tick_ms = 0, at_ms = 0;
    int at_count = 0;
    Frame last_one = { NULL, 0, NULL, 0 };
    for (int i = 0; i < 120; i++) {
        int8_t y = i % 60 < 40 ? 50 : 0;  /* (Mario walks, and stops: the camera follows him; running, he raises dust, which comes and goes) */
        double t0 = now_ms();
        sm64unity_tick(0, 0, y);
        tick_ms += now_ms() - t0;
        Frame tick_frame = copy_frame();
        t0 = now_ms();
        sm64unity_render_at(0);
        Frame zero = copy_frame();
        sm64unity_render_at(0.25f);
        Frame quarter = copy_frame();
        sm64unity_render_at(0.5f);
        Frame half = copy_frame();
        sm64unity_render_at(1);
        Frame one = copy_frame();
        at_ms += now_ms() - t0;
        at_count += 4;
        sm64unity_render_current();
        Frame current = copy_frame();

        float d = apart(tick_frame, half);
        if (d >= 0) { same_half++; worst_half = fmaxf(worst_half, d); }
        d = apart(one, current);
        if (d >= 0) { same_one++; worst_one = fmaxf(worst_one, d); }
        float m = apart(zero, one);
        if (m >= 0) { compared++; motion = fmaxf(motion, m); }
        if (last_one.v) {
            d = apart_mario(zero, last_one);
            if (d >= 0) { joined_mario++; worst_join_mario = fmaxf(worst_join_mario, d); if (d < 1) close_mario++; }
            float l = apart_alike(zero, last_one);
            if (l >= 0) { joined++; worst_join = fmaxf(worst_join, l); if (l < 10) close_level++; }
            if (getenv("VERBOSE")) printf("tick %d: Mario %.3f, the level %.3f\n", i, d, l);
        }
        d = off_half(zero, half, quarter);
        if (d >= 0) { even++; worst_even = fmaxf(worst_even, d); }
        if (last_one.v) free_frame(last_one);
        last_one = one;
        free_frame(tick_frame); free_frame(zero); free_frame(quarter); free_frame(half); free_frame(current);
    }

    printf("Over 120 ticks of Mario walking and stopping (the most a float moved in a tick: %.1f):\n", motion);
    CHECK(compared > 60 && motion > 1, "things moved within ticks (%d ticks compared)", compared);
    CHECK(same_half > 60 && worst_half < 0.05f, "t = 0.5 is the tick's own frame (%d ticks, %.5f apart at most)", same_half, worst_half);
    CHECK(same_one > 60 && worst_one < 0.05f, "t = 1 is sm64unity_render_current's (%d ticks, %.5f apart at most)", same_one, worst_one);
    /* (but for the game's own jumps: Mario's animation changing, as he comes to a stop, and what's made again each
     * frame, as a shadow is, which only has its halfway and its own) */
    CHECK(joined_mario > 60 && close_mario * 20 >= joined_mario * 19,
          "a tick's t = 1 is the next one's t = 0: Mario (within 1 in %d of %d ticks; %.1f at most)", close_mario, joined_mario, worst_join_mario);
    CHECK(joined > 60 && close_level * 10 >= joined * 9,
          "...and the level and what's in it (within 10 in %d of %d ticks; %.1f at most)", close_level, joined, worst_join);
    CHECK(even > 60 && worst_even < motion * 0.05f, "t = 0.25 is halfway to t = 0.5 (%d ticks, %.3f off at most)", even, worst_even);
    printf("  a tick (with its own frame) %.2f ms, a frame at t %.2f ms\n", tick_ms / 120, at_ms / at_count);
    free_frame(last_one);

    printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures != 0;
}
