/* The surroundings (Vision Pro: the host's Surroundings): one of the game's courses, whole and at rest, all round you
 * in place of your room (Options › Graphics › Surroundings). Included at the end of unity_bridge.c.
 *
 * - A course is its area's own geometry: the display lists its area's geo layout draws, layer by layer (as the master
 *   lists do, geo_process_master_list_sub), with no objects, water or anything else the game makes as it runs.
 * - Captured once (sm64unity_scenery_capture), between ticks, on the game thread: its display lists are run through
 *   the PC port's renderer as a frame of their own, which the host then takes as it takes any (sm64unity_batches),
 *   before the next tick draws the game's over it. Drawn as the room's are (sm64unity_mr_geometry): nothing culled or
 *   cut away. The level through an orthographic projection holding the whole world (±32768 units), so each vertex
 *   comes back to the world through it as the host undoes it (sm64unity_projections).
 * - The course's sky first, tagged UNITY_SCENERY_SKY_TAG: its panorama (skybox.c's tiles) on a dome round the origin,
 *   through no projection (dl_skybox_begin's), each vertex its direction from the eye UNITY_SCENERY_SKY_RADIUS away.
 * - The pieces of it the level places as objects (MODEL_LEVEL_GEOMETRY_*: the castle's tower, Tall, Tall Mountain's
 *   ledges, Whomp's Fortress's fortress) with it, each where the level places it.
 * - Another course: a line in unity_sceneries. Where you stand is where the level puts Mario when it's entered from
 *   the level select (its script's MARIO_POS); the host finds the ground under it. */
#include <math.h>
#include <PR/gu.h>
#include "sm64.h"
#include "geo_commands.h"
#include "game/geo_misc.h"
#include "gfx/gfx_pc.h"

#define UNITY_SCENERY_SKY_TAG 7
#define UNITY_SCENERY_SKY_RADIUS 10000
#define UNITY_SCENERY_LAYERS 8  /* (graph_node.h's GFX_NUM_MASTER_LISTS) */

struct UnitySceneryList { int layer; const Gfx *dl; };
/* A piece of the level it places as an object (MODEL_LEVEL_GEOMETRY_*): where, turned how far (degrees), drawn as */
struct UnitySceneryPiece { s16 pos[3]; s16 yaw; struct UnitySceneryList lists[3]; };
struct UnityScenery {
    const char *name;
    s8 background;            /* BACKGROUND_*: its sky */
    float spot[3]; s16 yaw;   /* where you stand, and the way you face (degrees, as MARIO_POS) */
    struct UnitySceneryList lists[8];
    const struct UnitySceneryPiece *pieces;  /* (to one with no lists), or none */
};

extern const Gfx castle_grounds_seg7_dl_07006D70[], castle_grounds_seg7_dl_070095F0[], castle_grounds_seg7_dl_0700A860[],
    castle_grounds_seg7_dl_0700B1D0[], castle_grounds_seg7_dl_0700BA20[], castle_grounds_seg7_dl_0700C430[],
    castle_grounds_seg7_dl_0700C210[];
extern const Gfx castle_courtyard_seg7_dl_070048B8[], castle_courtyard_seg7_dl_07005698[],
    castle_courtyard_seg7_dl_07005938[];
extern const Gfx bob_seg7_dl_07004390[], bob_seg7_dl_07009D80[], bob_seg7_dl_0700A470[], bob_seg7_dl_0700A920[],
    bob_seg7_dl_0700DD18[], bob_seg7_dl_0700E338[];
extern const Gfx jrb_seg7_dl_07002FD0[], jrb_seg7_dl_07004940[], jrb_seg7_dl_07004C78[], jrb_seg7_dl_070058C8[],
    jrb_seg7_dl_070069B0[], jrb_seg7_dl_07007570[], jrb_seg7_dl_07007718[];
extern const Gfx ccm_seg7_dl_0700B090[], ccm_seg7_dl_0700B1D8[], ccm_seg7_dl_0700C380[], ccm_seg7_dl_0700D578[],
    ccm_seg7_dl_0700DDF0[];
extern const Gfx lll_seg7_dl_070134E0[], lll_seg7_dl_070138F8[], lll_seg7_dl_070137C0[];
extern const Gfx ssl_seg7_dl_07009F48[], ssl_seg7_dl_0700BA78[], ssl_seg7_dl_0700BC18[], ssl_seg7_dl_0700BD00[];
extern const Gfx sl_seg7_dl_07005478[], sl_seg7_dl_070056B0[], sl_seg7_dl_070073D0[], sl_seg7_dl_07007880[],
    sl_seg7_dl_070088B0[], sl_seg7_dl_07008D58[], sl_seg7_dl_0700A5A0[];
extern const Gfx wf_seg7_dl_070050C8[], wf_seg7_dl_070052B8[], wf_seg7_dl_07005538[], wf_seg7_dl_07005690[];
extern const Gfx ttm_seg7_dl_0700A120[], ttm_seg7_dl_0700A2E0[];
extern const Gfx thi_seg7_dl_07005260[], thi_seg7_dl_07006968[], thi_seg7_dl_07007008[], thi_seg7_dl_070072E8[],
    thi_seg7_dl_070073C0[];

/* The pieces each course places (its area 1's special objects in collision.inc.c, special_presets.h's, and the
 * objects its script places in area 1), the near one of each piece's GEO_RENDER_RANGEs */
extern const Gfx castle_courtyard_seg7_dl_07005078[], castle_grounds_seg7_dl_0700A290[], ccm_seg7_dl_0700E708[], ccm_seg7_dl_0700E970[], ccm_seg7_dl_0700F440[], ccm_seg7_dl_0700F650[], ccm_seg7_dl_0700F780[], ccm_seg7_dl_0700FB00[], ccm_seg7_dl_0700FD08[], ccm_seg7_dl_07010660[], ccm_seg7_dl_070109D0[], ccm_seg7_dl_07010B50[], lll_seg7_dl_07013D28[], lll_seg7_dl_07014788[], lll_seg7_dl_07014BD8[], lll_seg7_dl_07015458[], lll_seg7_dl_07015C88[], lll_seg7_dl_07015E20[], lll_seg7_dl_07016250[], lll_seg7_dl_07016B00[], lll_seg7_dl_070174E0[], lll_seg7_dl_070178A8[], lll_seg7_dl_07017B50[], lll_seg7_dl_07017F40[], ttm_seg7_dl_0700A8C0[], ttm_seg7_dl_0700AB08[], ttm_seg7_dl_0700AF90[], ttm_seg7_dl_0700B0D0[], ttm_seg7_dl_0700B530[], ttm_seg7_dl_0700B670[], ttm_seg7_dl_0700BAD0[], ttm_seg7_dl_0700BC10[], ttm_seg7_dl_0700BE20[], ttm_seg7_dl_0700C070[], ttm_seg7_dl_0700C408[], ttm_seg7_dl_0700CAE0[], ttm_seg7_dl_0700CD10[], ttm_seg7_dl_0700D1D8[], ttm_seg7_dl_0700D688[], ttm_seg7_dl_0700DF78[], ttm_seg7_dl_0700E308[], ttm_seg7_dl_0700EAC8[], ttm_seg7_dl_0700EC58[], ttm_seg7_dl_0700F270[], ttm_seg7_dl_0700FA18[], ttm_seg7_dl_07010978[], ttm_seg7_dl_07010A68[], ttm_seg7_dl_07011128[], ttm_seg7_dl_07011608[], ttm_seg7_dl_07011C78[], ttm_seg7_dl_07011D78[], wf_seg7_dl_07005DD8[], wf_seg7_dl_070064E8[], wf_seg7_dl_07006820[], wf_seg7_dl_07007220[], wf_seg7_dl_07007518[], wf_seg7_dl_070087B0[], wf_seg7_dl_07009278[], wf_seg7_dl_07009780[], wf_seg7_dl_07009DB0[], wf_seg7_dl_0700ABA0[], wf_seg7_dl_0700AFB8[], wf_seg7_dl_0700BA28[], wf_seg7_dl_0700D028[], wf_seg7_dl_0700D300[];
static const struct UnitySceneryPiece unity_scenery_pieces_castle_grounds[] = {
    { { 0, 2867, -3924 }, 0, { { LAYER_OPAQUE, castle_grounds_seg7_dl_0700A290 } } },
    { { 0 } },
};
static const struct UnitySceneryPiece unity_scenery_pieces_castle_courtyard[] = {
    { { 0, 2048, 2662 }, 0, { { LAYER_OPAQUE, castle_courtyard_seg7_dl_07005078 } } },
    { { 0 } },
};
static const struct UnitySceneryPiece unity_scenery_pieces_wf[] = {
    { { 2305, 2432, -255 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_07005DD8 } } },
    { { 3405, 1664, -1791 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_070064E8 } } },
    { { 3840, 0, -2303 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_07006820 } } },
    { { 3840, 0, -1279 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_07006820 } } },
    { { 0, 0, 0 }, 0, { { LAYER_ALPHA, wf_seg7_dl_07007220 } } },
    { { 1757, 3519, -3151 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_07007518 } } },
    { { 3840, 794, 2688 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_07009780 } } },
    { { 1408, 2522, 2431 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_07009DB0 } } },
    { { 0, 3584, 0 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_070087B0 } } },
    { { 1280, 3584, 896 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_07009278 } } },
    { { 3584, 154, 4864 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_0700ABA0 }, { LAYER_TRANSPARENT_DECAL, wf_seg7_dl_0700AFB8 } } },
    { { 4608, 256, 1792 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_0700BA28 } } },
    { { -2499, 1792, -261 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_0700D028 } } },
    { { -2661, 384, 640 }, 0, { { LAYER_OPAQUE, wf_seg7_dl_0700D300 } } },
    { { 0 } },
};
static const struct UnitySceneryPiece unity_scenery_pieces_ccm[] = {
    { { -409, 2765, -1637 }, 0, { { LAYER_OPAQUE, ccm_seg7_dl_0700E708 }, { LAYER_ALPHA, ccm_seg7_dl_0700E970 } } },
    { { 2355, -4095, 4096 }, 0, { { LAYER_OPAQUE, ccm_seg7_dl_0700F440 }, { LAYER_ALPHA, ccm_seg7_dl_0700F650 }, { LAYER_TRANSPARENT, ccm_seg7_dl_0700F780 } } },
    { { -4210, -1446, 1874 }, 0, { { LAYER_OPAQUE, ccm_seg7_dl_0700FB00 } } },
    { { 2560, 2560, -1023 }, 0, { { LAYER_OPAQUE, ccm_seg7_dl_0700FB00 } } },
    { { -818, 102, 2048 }, 0, { { LAYER_TRANSPARENT, ccm_seg7_dl_0700FD08 } } },
    { { -511, -3071, -3583 }, 0, { { LAYER_OPAQUE, ccm_seg7_dl_07010660 }, { LAYER_ALPHA, ccm_seg7_dl_070109D0 }, { LAYER_TRANSPARENT, ccm_seg7_dl_07010B50 } } },
    { { 0 } },
};
static const struct UnitySceneryPiece unity_scenery_pieces_lll[] = {
    { { 3840, 0, -5631 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_07013D28 } } },
    { { 4992, 0, -639 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_07014788 } } },
    { { 7168, 0, 1408 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_07014BD8 } } },
    { { 0, 0, 3712 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_07015458 } } },
    { { -3199, 0, 3456 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_07015C88 }, { LAYER_ALPHA, lll_seg7_dl_07015E20 } } },
    { { -5119, 0, -2047 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_07016250 } } },
    { { 0, 0, 0 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_07016B00 } } },
    { { 0, 0, 6272 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_070174E0 } } },
    { { 5632, 0, 1408 }, 270, { { LAYER_OPAQUE, lll_seg7_dl_070178A8 } } },
    { { 2048, 0, 3456 }, 180, { { LAYER_OPAQUE, lll_seg7_dl_070178A8 } } },
    { { -4607, 0, 3456 }, 270, { { LAYER_OPAQUE, lll_seg7_dl_070178A8 } } },
    { { -5119, 0, -511 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_070178A8 } } },
    { { 0, 0, -2047 }, 0, { { LAYER_OPAQUE, lll_seg7_dl_07017B50 } } },
    { { -5115, 300, -3200 }, 90, { { LAYER_ALPHA, lll_seg7_dl_07017F40 } } },
    { { 0 } },
};
static const struct UnitySceneryPiece unity_scenery_pieces_ttm[] = {
    { { -3276, -4423, -3685 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700A8C0 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700AB08 } } },
    { { 7293, -5056, 1429 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700A8C0 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700AB08 } } },
    { { 4938, -5568, 5115 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700A8C0 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700AB08 } } },
    { { 4198, -4508, -2866 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700AF90 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700B0D0 } } },
    { { 1470, -4507, -4298 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700AF90 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700B0D0 } } },
    { { 3277, -4508, -4095 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700AF90 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700B0D0 } } },
    { { 3891, -4489, -3532 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700B530 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700B670 } } },
    { { 3277, -4489, -3071 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700B530 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700B670 } } },
    { { 2509, -4489, -3378 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700B530 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700B670 } } },
    { { 534, -4490, -4176 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700B530 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700B670 } } },
    { { 2358, -4594, -4386 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700BAD0 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700BC10 } } },
    { { 1843, -4515, -3583 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700BAD0 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700BC10 } } },
    { { 2317, -4635, -3838 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700BAD0 }, { LAYER_TRANSPARENT, ttm_seg7_dl_0700BC10 } } },
    { { 102, -4363, 5734 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700BE20 } } },
    { { 4710, -4656, -101 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700C070 } } },
    { { 5018, -4249, -3481 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700C408 } } },
    { { -306, -3356, 3584 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700CAE0 } } },
    { { 1434, -2279, 3277 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700CD10 } } },
    { { 2970, -1854, 4301 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700D1D8 } } },
    { { 4608, -1854, 2560 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700D688 } } },
    { { 2355, 1309, 1229 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700DF78 } } },
    { { 1843, 1295, 1024 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700E308 } } },
    { { 819, 2349, -101 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_0700EAC8 }, { LAYER_ALPHA, ttm_seg7_dl_0700EC58 } } },
    { { -1945, -918, -3071 }, 0, { { LAYER_ALPHA, ttm_seg7_dl_0700F270 }, { LAYER_OPAQUE, ttm_seg7_dl_0700FA18 } } },
    { { -1842, -1791, -2866 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_07010978 }, { LAYER_ALPHA, ttm_seg7_dl_07010A68 } } },
    { { -1228, -613, -3071 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_07011128 } } },
    { { -1740, -204, -2354 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_07011608 } } },
    { { -2764, -2661, 3789 }, 0, { { LAYER_OPAQUE, ttm_seg7_dl_07011C78 }, { LAYER_ALPHA, ttm_seg7_dl_07011D78 } } },
    { { 0 } },
};

/* (each area's geo.inc.c, in its order; MARIO_POS from each level's script.c, where Mario lands entering it, the
 * courtyard's turned round to face into it rather than the castle wall). The menu's names for them: patch_sm64ex.py's
 * SCENERIES, after its first (your room), in this order */
static const struct UnityScenery unity_sceneries[] = {
    { "Castle Grounds", BACKGROUND_OCEAN_SKY, { -1328, 260, 4664 }, 180, {
        { LAYER_OPAQUE, castle_grounds_seg7_dl_07006D70 }, { LAYER_OPAQUE, castle_grounds_seg7_dl_070095F0 },
        { LAYER_ALPHA, castle_grounds_seg7_dl_0700A860 }, { LAYER_TRANSPARENT_DECAL, castle_grounds_seg7_dl_0700B1D0 },
        { LAYER_ALPHA, castle_grounds_seg7_dl_0700BA20 }, { LAYER_OPAQUE_DECAL, castle_grounds_seg7_dl_0700C430 },
        { LAYER_OPAQUE, castle_grounds_seg7_dl_0700C210 } }, unity_scenery_pieces_castle_grounds },
    { "Castle Courtyard", BACKGROUND_OCEAN_SKY, { -14, 0, -201 }, 180, {
        { LAYER_OPAQUE, castle_courtyard_seg7_dl_070048B8 }, { LAYER_TRANSPARENT_DECAL, castle_courtyard_seg7_dl_07005698 },
        { LAYER_ALPHA, castle_courtyard_seg7_dl_07005938 } }, unity_scenery_pieces_castle_courtyard },
    { "Bob-omb Battlefield", BACKGROUND_OCEAN_SKY, { -6558, 0, 6464 }, 135, {
        { LAYER_OPAQUE, bob_seg7_dl_07004390 }, { LAYER_OPAQUE, bob_seg7_dl_07009D80 },
        { LAYER_TRANSPARENT_DECAL, bob_seg7_dl_0700A470 }, { LAYER_ALPHA, bob_seg7_dl_0700A920 },
        { LAYER_OPAQUE, bob_seg7_dl_0700DD18 }, { LAYER_OPAQUE, bob_seg7_dl_0700E338 } } },
    { "Whomp's Fortress", BACKGROUND_BELOW_CLOUDS, { 2600, 256, 5120 }, 90, {
        { LAYER_OPAQUE, wf_seg7_dl_070050C8 }, { LAYER_OPAQUE_DECAL, wf_seg7_dl_070052B8 },
        { LAYER_TRANSPARENT_DECAL, wf_seg7_dl_07005538 }, { LAYER_TRANSPARENT, wf_seg7_dl_07005690 } }, unity_scenery_pieces_wf },
    { "Jolly Roger Bay", BACKGROUND_ABOVE_CLOUDS, { -6750, 1126, 1482 }, 90, {
        { LAYER_ALPHA, jrb_seg7_dl_07002FD0 }, { LAYER_OPAQUE, jrb_seg7_dl_07004940 }, { LAYER_OPAQUE, jrb_seg7_dl_07004C78 },
        { LAYER_OPAQUE, jrb_seg7_dl_070058C8 }, { LAYER_OPAQUE, jrb_seg7_dl_070069B0 }, { LAYER_OPAQUE, jrb_seg7_dl_07007570 },
        { LAYER_ALPHA, jrb_seg7_dl_07007718 } } },
    { "Cool, Cool Mountain", BACKGROUND_SNOW_MOUNTAINS, { -1512, 2560, -2305 }, 140, {
        { LAYER_OPAQUE, ccm_seg7_dl_0700B090 }, { LAYER_OPAQUE, ccm_seg7_dl_0700B1D8 }, { LAYER_OPAQUE, ccm_seg7_dl_0700C380 },
        { LAYER_ALPHA, ccm_seg7_dl_0700D578 }, { LAYER_TRANSPARENT_DECAL, ccm_seg7_dl_0700DDF0 } }, unity_scenery_pieces_ccm },
    { "Lethal Lava Land", BACKGROUND_FLAMING_SKY, { -3839, 154, 6272 }, 90, {
        { LAYER_OPAQUE, lll_seg7_dl_070134E0 }, { LAYER_ALPHA, lll_seg7_dl_070138F8 }, { LAYER_ALPHA, lll_seg7_dl_070137C0 } }, unity_scenery_pieces_lll },
    { "Shifting Sand Land", BACKGROUND_DESERT, { 653, 38, 6566 }, 88, {
        { LAYER_OPAQUE, ssl_seg7_dl_07009F48 }, { LAYER_OPAQUE, ssl_seg7_dl_0700BA78 }, { LAYER_ALPHA, ssl_seg7_dl_0700BC18 },
        { LAYER_TRANSPARENT_DECAL, ssl_seg7_dl_0700BD00 } } },
    { "Snowman's Land", BACKGROUND_SNOW_MOUNTAINS, { 5541, 1024, 443 }, 270, {
        { LAYER_OPAQUE, sl_seg7_dl_07005478 }, { LAYER_TRANSPARENT, sl_seg7_dl_070056B0 }, { LAYER_OPAQUE, sl_seg7_dl_070073D0 },
        { LAYER_ALPHA, sl_seg7_dl_07007880 }, { LAYER_TRANSPARENT, sl_seg7_dl_070088B0 },
        { LAYER_TRANSPARENT_DECAL, sl_seg7_dl_07008D58 }, { LAYER_OPAQUE, sl_seg7_dl_0700A5A0 } } },
    { "Tall, Tall Mountain", BACKGROUND_OCEAN_SKY, { 102, -4332, 5734 }, 45, {
        { LAYER_OPAQUE, ttm_seg7_dl_0700A120 }, { LAYER_OPAQUE, ttm_seg7_dl_0700A2E0 } }, unity_scenery_pieces_ttm },
    { "Tiny-Huge Island", BACKGROUND_OCEAN_SKY, { -7372, -2969, 7373 }, 149, {
        { LAYER_OPAQUE, thi_seg7_dl_07005260 }, { LAYER_OPAQUE, thi_seg7_dl_07006968 }, { LAYER_ALPHA, thi_seg7_dl_07007008 },
        { LAYER_TRANSPARENT, thi_seg7_dl_070072E8 }, { LAYER_TRANSPARENT_DECAL, thi_seg7_dl_070073C0 } } },
};
#define UNITY_SCENERY_COUNT ((int) (sizeof(unity_sceneries) / sizeof(unity_sceneries[0])))

/* Each layer's render mode, z-buffered (rendering_graph_node.c's renderModeTable_1Cycle and _2Cycle) */
static const u32 unity_scenery_modes[2][UNITY_SCENERY_LAYERS] = {
    { G_RM_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_DECAL, G_RM_AA_ZB_OPA_INTER, G_RM_AA_ZB_TEX_EDGE,
      G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_DECAL, G_RM_AA_ZB_XLU_INTER },
    { G_RM_ZB_OPA_SURF2, G_RM_AA_ZB_OPA_SURF2, G_RM_AA_ZB_OPA_DECAL2, G_RM_AA_ZB_OPA_INTER2, G_RM_AA_ZB_TEX_EDGE2,
      G_RM_AA_ZB_XLU_SURF2, G_RM_AA_ZB_XLU_DECAL2, G_RM_AA_ZB_XLU_INTER2 },
};

EXPORT const char *sm64unity_sky_tile(int background, int index);

static Gfx unity_scenery_gfx[2048];
static Vtx unity_scenery_sky[8 * 8 * 4];
static Mtx unity_scenery_ortho, unity_scenery_identity, unity_scenery_placed[64];
static Vp unity_scenery_viewport = { { { 640, 480, 511, 0 }, { 640, 480, 511, 0 } } };

/* A point on the sky's dome: x along its panorama (1280 units round, skybox.c's SKYBOX_WIDTH; further right turning
 * clockwise from +z, seen from above), y up it (4 units a degree, 480 the horizon) */
static void unity_scenery_sky_vertex(Vtx *v, float x, float y, s16 s, s16 t) {
    float yaw = x / 1280.f * 2.f * (float) M_PI;
    float pitch = (y - 480.f) / 4.f * (float) M_PI / 180.f;
    if (pitch > (float) M_PI / 2) pitch = (float) M_PI / 2;
    if (pitch < -(float) M_PI / 2) pitch = -(float) M_PI / 2;
    v->v.ob[0] = (s16) (-sinf(yaw) * cosf(pitch) * UNITY_SCENERY_SKY_RADIUS);
    v->v.ob[1] = (s16) (sinf(pitch) * UNITY_SCENERY_SKY_RADIUS);
    v->v.ob[2] = (s16) (cosf(yaw) * cosf(pitch) * UNITY_SCENERY_SKY_RADIUS);
    v->v.flag = 0;
    v->v.tc[0] = s; v->v.tc[1] = t;
    v->v.cn[0] = v->v.cn[1] = v->v.cn[2] = v->v.cn[3] = 255;
}

static void unity_scenery_tag(Gfx **g, int tag) {
    (*g)->words.w0 = 0xD2000000;
    (*g)->words.w1 = tag;
    (*g)++;
}

EXPORT int sm64unity_scenery_count(void) { return UNITY_SCENERY_COUNT; }
EXPORT const char *sm64unity_scenery_name(int scene) {
    return scene >= 0 && scene < UNITY_SCENERY_COUNT ? unity_sceneries[scene].name : NULL;
}
/* Where you stand in it (x, y, z, game units) and the way you face (yaw, degrees) */
EXPORT int sm64unity_scenery_spot(int scene, float *out) {
    if (scene < 0 || scene >= UNITY_SCENERY_COUNT || !out) return 0;
    const struct UnityScenery *s = &unity_sceneries[scene];
    out[0] = s->spot[0]; out[1] = s->spot[1]; out[2] = s->spot[2]; out[3] = s->yaw;
    return 1;
}

/* The course drawn as the bridge's frame, for the host to take before the next tick (1), or not (0) */
EXPORT int sm64unity_scenery_capture(int scene) {
    if (!initialized || scene < 0 || scene >= UNITY_SCENERY_COUNT) return 0;
    const struct UnityScenery *s = &unity_sceneries[scene];
    Gfx *g = unity_scenery_gfx;
    guOrtho(&unity_scenery_ortho, -32768, 32768, -32768, 32768, -32768, 32768, 1.f);
    guMtxIdent(&unity_scenery_identity);
    /* (as the game's frame begins: game_init.c's my_rdp_init and my_rsp_init) */
    gDPPipeSync(g++);
    gDPSetCycleType(g++, G_CYC_1CYCLE);
    gDPSetTextureLOD(g++, G_TL_TILE);
    gDPSetTextureLUT(g++, G_TT_NONE);
    gDPSetTexturePersp(g++, G_TP_PERSP);
    gDPSetTextureFilter(g++, G_TF_BILERP);
    gDPSetCombineMode(g++, G_CC_SHADE, G_CC_SHADE);
    gSPViewport(g++, &unity_scenery_viewport);
    gSPClearGeometryMode(g++, G_SHADE | G_SHADING_SMOOTH | G_CULL_BOTH | G_FOG | G_LIGHTING | G_TEXTURE_GEN
                         | G_TEXTURE_GEN_LINEAR | G_LOD);
    gSPSetGeometryMode(g++, G_SHADE | G_SHADING_SMOOTH | G_LIGHTING);
    gSPNumLights(g++, NUMLIGHTS_1);
    gSPTexture(g++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    /* The sky: 8 tiles round (the panorama's last two columns repeat its first), 8 up, no depth */
    unity_scenery_tag(&g, UNITY_SCENERY_SKY_TAG);
    gDPSetRenderMode(g++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gSPDisplayList(g++, dl_skybox_begin);
    gSPDisplayList(g++, dl_skybox_tile_tex_settings);
    Vtx *v = unity_scenery_sky;
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++, v += 4) {
            float x0 = col * 160.f, x1 = x0 + 160.f, y0 = 960.f - row * 120.f, y1 = y0 - 120.f;
            unity_scenery_sky_vertex(&v[0], x0, y0, 0, 0);
            unity_scenery_sky_vertex(&v[1], x0, y1, 0, 31 << 5);
            unity_scenery_sky_vertex(&v[2], x1, y1, 31 << 5, 31 << 5);
            unity_scenery_sky_vertex(&v[3], x1, y0, 31 << 5, 0);
            const char *tile = sm64unity_sky_tile(s->background, row * 10 + col);
            if (!tile) continue;
            gLoadBlockTexture(g++, 32, 32, G_IM_FMT_RGBA, tile);
            gSPVertex(g++, v, 4, 0);
            gSPDisplayList(g++, dl_draw_quad_verts_0123);
        }
    }
    gSPDisplayList(g++, dl_skybox_end);
    unity_scenery_tag(&g, 0);
    /* The level, layer by layer */
    gSPMatrix(g++, &unity_scenery_ortho, G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPMatrix(g++, &unity_scenery_identity, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    gDPPipeSync(g++);
    gSPSetGeometryMode(g++, G_ZBUFFER);
    int pieces = 0;
    while (s->pieces && s->pieces[pieces].lists[0].dl && pieces < 64) {
        /* (where an object's model goes, turned about y: mtxf_rotate_zxy_and_translate's) */
        const struct UnitySceneryPiece *p = &s->pieces[pieces];
        float c = cosf(p->yaw * (float) M_PI / 180.f), n = sinf(p->yaw * (float) M_PI / 180.f);
        float m[4][4] = { { c, 0, -n, 0 }, { 0, 1, 0, 0 }, { n, 0, c, 0 }, { p->pos[0], p->pos[1], p->pos[2], 1 } };
        guMtxF2L(m, &unity_scenery_placed[pieces++]);
    }
    for (int layer = 0; layer < UNITY_SCENERY_LAYERS; layer++) {
        int set = 0;
        for (int i = 0; i < 8 && s->lists[i].dl; i++) {
            if (s->lists[i].layer != layer) continue;
            if (!set) { gDPSetRenderMode(g++, unity_scenery_modes[0][layer], unity_scenery_modes[1][layer]); set = 1; }
            gSPDisplayList(g++, s->lists[i].dl);
        }
        for (int k = 0; k < pieces; k++) {
            for (int i = 0; i < 3 && s->pieces[k].lists[i].dl; i++) {
                if (s->pieces[k].lists[i].layer != layer) continue;
                if (!set) { gDPSetRenderMode(g++, unity_scenery_modes[0][layer], unity_scenery_modes[1][layer]); set = 1; }
                gSPMatrix(g++, &unity_scenery_placed[k], G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
                gSPDisplayList(g++, s->pieces[k].lists[i].dl);
                gSPMatrix(g++, &unity_scenery_identity, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
            }
        }
    }
    gSPEndDisplayList(g++);

    /* Run as a frame of the room's (nothing culled), the game's own state as it was after */
    int mr = mr_geometry, far = draw_far, tag = raw_tag, audio = audio_count;
    uint64_t frames = frame_count;
    mr_geometry = 1; draw_far = 0; unity_set_tag(0);
    gfx_start_frame();
    gfx_run(unity_scenery_gfx);
    gfx_end_frame();
    mr_geometry = mr; draw_far = far; unity_set_tag(tag); audio_count = audio; frame_count = frames;
    return bridge_error == 0 && batch_count > 0;
}
