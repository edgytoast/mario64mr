/* Headless test of Graphics › Diorama walls (unity_mr.c's unity_cutaway): in a diorama, triangles culled from behind
 * are left out when they face away from your head, and the level's walls between your eyes and Mario are left out;
 * the rest is drawn, and nothing changes with the option off or outside a diorama.
 * And the pause menu's reported (sm64unity_menu), for the host to show it over a diorama, and the level and area
 * (sm64unity_area), for a diorama to start again on Mario in another.
 * Run by run_room_objects_test.sh (TEST=cutaway_test). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "sm64.h"
#include "types.h"
#include "game/level_update.h"
#include "game/object_list_processor.h"
#include "game/mario.h"
#include "pc/cliopts.h"
#include "pc/unity_options.h"

int sm64unity_init(const char *);
int sm64unity_tick(uint16_t, int8_t, int8_t);
int sm64unity_stage(void);
void sm64unity_cursor(int, float, float);
void sm64unity_mr_geometry(int);
void sm64unity_draw_far(int);
void sm64unity_billboards(int, float, float, float, float, float, float);
int sm64unity_render_current(void);
int sm64unity_batch_size(void);
const void *sm64unity_batches(int *);
const int *sm64unity_tags(void);
int unity_cutaway(const float *, const float *, const float *, int, int);
void unity_set_tag(int);
const float *unity_camera_view(void);
int sm64unity_menu(void);
int sm64unity_area(void);

static int failures;
#define CHECK(c, ...) do { if (c) printf("  ok   " __VA_ARGS__); else { printf("  FAIL " __VA_ARGS__); failures++; } printf("\n"); } while (0)

static void tick(uint16_t b) { sm64unity_tick(b, 0, 0); sm64unity_render_current(); }
static void ticks(int n) { for (int i = 0; i < n; i++) tick(0); }

static int into_castle_grounds(int argc, char **argv) {
    gCLIOpts.SkipIntro = 1;
    if (!sm64unity_init(argc > 1 ? argv[1] : ".")) { printf("init failed\n"); return 0; }
    sm64unity_mr_geometry(1);
    for (int i = 0; i < 2000 && sm64unity_stage() != 2; i++) tick(i % 20 < 2 ? START_BUTTON : 0);
    for (int i = 0; i < 2000 && (sm64unity_stage() != 3 || !gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS); i++) {
        sm64unity_cursor(1, 62, 77);
        tick(i % 20 < 2 ? A_BUTTON : 0);
    }
    sm64unity_cursor(0, 0, 0);
    if (!gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS) { printf("never got into Castle Grounds\n"); return 0; }
    ticks(200);
    return 1;
}

/* The frame's triangles: all of them, and Mario's (tag 1). (struct UnityBatch's triangle_count, after shader_id,
 * first_float and float_count) */
static void count_triangles(int *all, int *mario) {
    int n, size = sm64unity_batch_size();
    const char *batches = sm64unity_batches(&n);
    const int *tags = sm64unity_tags();
    *all = *mario = 0;
    for (int i = 0; i < n; i++) {
        int triangles;
        memcpy(&triangles, batches + i * size + 3 * sizeof(int), sizeof(int));
        *all += triangles;
        if (tags[i] == 1) *mario += triangles;
    }
}

static void set3(float *v, float x, float y, float z) { v[0] = x; v[1] = y; v[2] = z; }

int main(int argc, char **argv) {
    if (!into_castle_grounds(argc, argv)) return 1;
    gUnityOptions[UNITY_OPT_DIORAMA_WALLS] = 1;

    printf("Facing away from your head:\n");
    /* A triangle at z = -1000 in the camera's view space, counter-clockwise from the origin (its front towards it) */
    float a[3], b[3], c[3];
    set3(a, -100, -100, -1000); set3(b, 100, -100, -1000); set3(c, 0, 100, -1000);
    sm64unity_draw_far(1);
    sm64unity_billboards(1, 0, 0, 0, 0, 1, 0);
    unity_set_tag(0);
    CHECK(!unity_cutaway(a, b, c, 1, 1), "its front towards your head: drawn");
    CHECK(unity_cutaway(a, c, b, 1, 1), "its back towards your head, culled from behind: left out");
    CHECK(!unity_cutaway(a, c, b, 0, 1), "its back towards you, not culled from behind (two-sided): drawn");
    sm64unity_billboards(1, 0, 0, -2000, 0, 1, 0);
    CHECK(unity_cutaway(a, b, c, 1, 1), "your head moved behind it: left out");
    CHECK(!unity_cutaway(a, b, c, 1, 0), "the HUD (not a perspective): drawn");
    gUnityOptions[UNITY_OPT_DIORAMA_WALLS] = 0;
    CHECK(!unity_cutaway(a, b, c, 1, 1), "Diorama walls: Shown, drawn");
    gUnityOptions[UNITY_OPT_DIORAMA_WALLS] = 1;
    sm64unity_draw_far(0);
    CHECK(!unity_cutaway(a, b, c, 1, 1), "not in a diorama: drawn");
    sm64unity_draw_far(1);

    printf("Between your eyes and Mario:\n");
    /* Mario's middle in the camera's view space; your head 1000 up and 1000 back from him (the view's up: y) */
    const float *m = unity_camera_view();
    float at[3] = { gMarioState->pos[0], gMarioState->pos[1] + 80, gMarioState->pos[2] }, mario[3];
    for (int i = 0; i < 3; i++) mario[i] = at[0] * m[i] + at[1] * m[4 + i] + at[2] * m[8 + i] + m[12 + i];
    float eye[3] = { mario[0], mario[1] + 1000, mario[2] + 1000 };
    sm64unity_billboards(1, eye[0], eye[1], eye[2], 0, 1, 0);
    /* A wall facing you (+z) halfway there, round where the way to Mario crosses it: two-sided, so only the second
     * test can leave it out */
    float z = mario[2] + 500, y = mario[1] + 500;
    set3(a, mario[0] - 500, y - 500, z); set3(b, mario[0] + 500, y - 500, z); set3(c, mario[0], y + 500, z);
    CHECK(unity_cutaway(a, b, c, 0, 1), "a wall of the level across the way: left out");
    unity_set_tag(0x100);
    CHECK(!unity_cutaway(a, b, c, 0, 1), "an object's: drawn");
    unity_set_tag(1);
    CHECK(!unity_cutaway(a, b, c, 0, 1), "Mario's own: drawn");
    unity_set_tag(0);
    float off[3][3];
    for (int i = 0; i < 3; i++) { off[0][i] = a[i]; off[1][i] = b[i]; off[2][i] = c[i]; }
    for (int i = 0; i < 3; i++) off[i][0] += 3000;
    CHECK(!unity_cutaway(off[0], off[1], off[2], 0, 1), "a wall off to the side: drawn");
    float behind[3][3];
    for (int i = 0; i < 3; i++) { behind[0][i] = a[i]; behind[1][i] = b[i]; behind[2][i] = c[i]; }
    for (int i = 0; i < 3; i++) { behind[i][2] -= 1000; behind[i][1] -= 1000; }
    CHECK(!unity_cutaway(behind[0], behind[1], behind[2], 0, 1), "a wall behind Mario: drawn");
    /* A floor halfway there, level (its face up), under the way to Mario */
    set3(a, mario[0] - 500, y, z + 500); set3(b, mario[0] + 500, y, z + 500); set3(c, mario[0], y, z - 500);
    CHECK(!unity_cutaway(a, b, c, 0, 1), "a floor across the way: drawn");

    printf("Castle Grounds as a diorama, from the game camera:\n");
    sm64unity_billboards(1, 0, 0, 0, 0, 1, 0);
    int shown, shownMario, cut, cutMario;
    gUnityOptions[UNITY_OPT_DIORAMA_WALLS] = 0;
    tick(0);
    count_triangles(&shown, &shownMario);
    gUnityOptions[UNITY_OPT_DIORAMA_WALLS] = 1;
    tick(0);
    count_triangles(&cut, &cutMario);
    printf("  (%d triangles shown, %d cut away; Mario's %d, %d)\n", shown, cut, shownMario, cutMario);
    CHECK(cut > 0 && cut < shown, "fewer triangles drawn with the walls cut away");
    CHECK(cutMario > 0 && cutMario < shownMario, "Mario still drawn, his far side left out");

    printf("Where it is, for a diorama to start again on Mario in another (sm64unity_area):\n");
    CHECK(sm64unity_area() == LEVEL_CASTLE_GROUNDS * 16 + 1, "Castle Grounds, area 1 (%d)", sm64unity_area());

    printf("The pause menu, for the host to show over a diorama (sm64unity_menu):\n");
    CHECK(!sm64unity_menu(), "playing: no menu");
    int menu = 0;
    for (int i = 0; i < 60 && !menu; i++) { tick(i < 2 ? START_BUTTON : 0); menu = sm64unity_menu(); }
    CHECK(menu, "START: the pause menu's up");
    for (int i = 0; i < 60 && menu; i++) { tick(i % 20 < 2 ? START_BUTTON : 0); menu = sm64unity_menu(); }
    CHECK(!menu, "START again: gone");

    printf("%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures != 0;
}
