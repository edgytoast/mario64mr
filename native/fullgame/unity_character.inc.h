/* Play as anyone (README, "Play as anyone"): Mario drawn as another of the game's characters, a Goomba, Toad, Peach,
 * Bowser, moving as Mario does (his physics, his moves, his hitbox) but with its own look, its own animations and a
 * jump to suit its build. Included after unity_marios.inc.h (in surface_load.c).
 *
 * - The Character option (UNITY_OPT_CHARACTER, the pause menu's Graphics; sm64unity_character): 0 is Mario.
 * - Drawn twice (geo_process_object, patched: unity_character_draw). First Mario's own model with nothing drawn
 *   (unity_character_drop: geo_append_display_list drops what it's given), so what's worked out from his skeleton
 *   still is, his hand's held object above all, which is drawn (geo_process_held_object lifts the drop). Then, the
 *   same object, the character's model, animation and natural size swapped in: its draws are Mario's object's, so
 *   they're tagged as his (1, 2 its shadow) and go wherever his go (the window, the room, the disc stage), with its
 *   own shadow. Its object fields neutral while it's drawn (opacity 255, the rest 0: what a model's geo functions
 *   read, an eye's blink, a fade), Mario's back after.
 * - One with no shadow of its own (Monty Mole: it lives in a hole) keeps Mario's.
 * - Its models built once each from their geo layouts, into memory of their own (as the chest's are,
 *   unity_chest_model): there in every level, not only where the character lives.
 * - Its animation from what Mario's doing (unity_character_state): idle, walking, running, a jump, a fall, swimming,
 *   crouching, an attack, hurt, carrying; each to one of its own, or the next best (UNITY_CHARACTER_FALLBACK).
 *   Walking and running at the pace of his speed. One with no legs to walk on (a Thwomp, a Piranha Plant) hops
 *   along as it goes, leaning into it (unity_character_hop).
 * - Its jump (unity_character_jump, from set_mario_action_airborne): every jump's starting speed up times the square
 *   root of its jump height (its fraction of Mario's), so with gravity as it is, it reaches that fraction as high. */

#include "engine/geo_layout.h"
#include "engine/graph_node.h"
#include "game/memory.h"

enum {
    UNITY_CHAR_IDLE, UNITY_CHAR_WALK, UNITY_CHAR_RUN, UNITY_CHAR_JUMP, UNITY_CHAR_FALL, UNITY_CHAR_SWIM,
    UNITY_CHAR_CROUCH, UNITY_CHAR_ATTACK, UNITY_CHAR_HURT, UNITY_CHAR_CARRY, UNITY_CHAR_STATES
};
/* Each state's next best, when a character hasn't one of its own */
static const s8 UNITY_CHARACTER_FALLBACK[UNITY_CHAR_STATES] = {
    -1, UNITY_CHAR_IDLE, UNITY_CHAR_WALK, UNITY_CHAR_FALL, UNITY_CHAR_IDLE, UNITY_CHAR_WALK,
    UNITY_CHAR_IDLE, UNITY_CHAR_IDLE, UNITY_CHAR_FALL, UNITY_CHAR_WALK
};
#define UNITY_CHAR_NONE -1

/* Each one (its name, as the menu and host show it: patch_sm64ex.py's CHARACTERS, in the same order) */
struct UnityCharacter {
    const char *name;
    const GeoLayout *geo;
    const struct Animation *const *anims;
    float scale;    /* its natural size, as its behaviour makes it */
    float jump;     /* jump height, a fraction of Mario's */
    float pace;     /* Mario's forward speed its walk (and run) look right at, played at 1x */
    s8 anim[UNITY_CHAR_STATES];  /* each state's animation (an index in anims), or UNITY_CHAR_NONE */
    float hop;      /* (no legs to walk on) how high it hops as it goes, units: 0 none */
    s16 lean;       /* how far it leans into going at a run */
};
#define N UNITY_CHAR_NONE

extern const GeoLayout goomba_geo[];
extern const struct Animation *const goomba_seg8_anims_0801DA4C[];
extern const GeoLayout black_bobomb_geo[];
extern const struct Animation *const bobomb_seg8_anims_0802396C[];
extern const GeoLayout toad_geo[];
extern const struct Animation *const toad_seg6_anims_0600FB58[];
extern const GeoLayout peach_geo[];
extern const struct Animation *const peach_seg5_anims_0501C41C[];
extern const GeoLayout yoshi_geo[];
extern const struct Animation *const yoshi_seg5_anims_05024100[];
extern const GeoLayout koopa_with_shell_geo[];
extern const struct Animation *const koopa_seg6_anims_06011364[];
extern const GeoLayout ukiki_geo[];
extern const struct Animation *const ukiki_seg5_anims_05015784[];
extern const GeoLayout penguin_geo[];
extern const struct Animation *const penguin_seg5_anims_05008B74[];
extern const GeoLayout chuckya_geo[];
extern const struct Animation *const chuckya_seg8_anims_0800C070[];
extern const GeoLayout bully_geo[];
extern const struct Animation *const bully_seg5_anims_0500470C[];
extern const GeoLayout chilly_chief_geo[];
extern const struct Animation *const chilly_chief_seg6_anims_06003994[];
extern const GeoLayout king_bobomb_geo[];
extern const struct Animation *const king_bobomb_seg5_anims_0500FE30[];
extern const GeoLayout bobomb_buddy_geo[];
extern const GeoLayout spindrift_geo[];
extern const struct Animation *const spindrift_seg5_anims_05002D68[];
extern const GeoLayout monty_mole_geo[];
extern const struct Animation *const monty_mole_seg5_anims_05007248[];
extern const GeoLayout mips_geo[];
extern const struct Animation *const mips_seg6_anims_06015634[];
extern const GeoLayout moneybag_geo[];
extern const struct Animation *const moneybag_seg6_anims_06005E5C[];
extern const GeoLayout scuttlebug_geo[];
extern const struct Animation *const scuttlebug_seg6_anims_06015064[];
extern const GeoLayout heave_ho_geo[];
extern const struct Animation *const heave_ho_seg5_anims_0501534C[];
extern const GeoLayout mr_blizzard_geo[];
extern const struct Animation *const snowman_seg5_anims_0500D118[];
extern const GeoLayout whomp_geo[];
extern const struct Animation *const whomp_seg6_anims_06020A04[];
extern const GeoLayout thwomp_geo[];
extern const GeoLayout chain_chomp_geo[];
extern const struct Animation *const chain_chomp_seg6_anims_06025178[];
extern const GeoLayout piranha_plant_geo[];
extern const struct Animation *const piranha_plant_seg6_anims_0601C31C[];
extern const GeoLayout bowser_geo[];
extern const struct Animation *const bowser_seg6_anims_06057690[];

/*                                   idle walk run jump fall swim crouch attack hurt carry */
static const struct UnityCharacter unity_characters[] = {
    { "Mario", NULL, NULL, 1.f, 1.f, 1.f, { N, N, N, N, N, N, N, N, N, N } },
    /* (one animation, its walk: still, it's held at its first frame) */
    { "Goomba", goomba_geo, goomba_seg8_anims_0801DA4C, 1.5f, 0.4f, 10.f,
      { 0, 0, 0, N, 0, N, N, N, N, N } },
    /* (walking; held, its legs kicking: its fall) */
    { "Bob-omb", black_bobomb_geo, bobomb_seg8_anims_0802396C, 1.f, 0.5f, 12.f,
      { 0, 0, 0, 1, 1, N, N, N, 1, N } },
    /* (standing as he does in the castle; walking as the two at the end walk back to it) */
    { "Toad", toad_geo, toad_seg6_anims_0600FB58, 1.0f, 1.0f, 12.f,
      { 6, 1, 1, N, N, N, N, N, N, 1 } },
    /* (standing as she does once she's come down; walking as she does back to the castle; floating down for a jump; the kiss her attack) */
    { "Peach", peach_geo, peach_seg5_anims_0501C41C, 1.0f, 1.0f, 12.f,
      { 5, 3, 3, 4, 4, N, N, 10, N, 3 } },
    /* (idle, walking, and his jump off the castle roof) */
    { "Yoshi", yoshi_geo, yoshi_seg5_anims_05024100, 1.0f, 1.0f, 10.f,
      { 0, 1, 1, 2, 2, N, N, N, N, 1 } },
    /* (Koopa the Quick's wait and race, and the walk they share) */
    { "Koopa", koopa_with_shell_geo, koopa_seg6_anims_06011364, 1.5f, 1.0f, 10.f,
      { 7, 9, 12, N, N, N, N, N, N, 9 } },
    /* (itching; walking; running; jumping, landing; a handstand for crouching; screeching its attack) */
    { "Ukiki", ukiki_geo, ukiki_seg5_anims_05015784, 1.0f, 1.25f, 12.f,
      { 9, 1, 0, 8, 7, N, 10, 4, 3, 1 } },
    /* (the lost baby penguin: standing, waddling) */
    { "Tuxie", penguin_geo, penguin_seg5_anims_05008B74, 1.0f, 0.6f, 8.f,
      { 3, 0, 0, N, N, N, N, N, N, 0 } },
    /* (Tuxie's mother and the racing penguin's size) */
    { "Big Penguin", penguin_geo, penguin_seg5_anims_05008B74, 4.0f, 0.6f, 12.f,
      { 3, 0, 0, N, N, N, N, N, N, 0 } },
    /* (wandering; holding what it grabbed; its throw) */
    { "Chuckya", chuckya_geo, chuckya_seg8_anims_0800C070, 2.0f, 0.8f, 10.f,
      { 5, 4, 4, N, N, N, N, 3, N, 1 } },
    /* (charging (held still, idle); its shove; knocked back) */
    { "Bully", bully_geo, bully_seg5_anims_0500470C, 1.0f, 0.5f, 12.f,
      { 0, 0, 0, N, N, N, N, 3, 1, N } },
    /* (the Bully's animations, in ice) */
    { "Chill Bully", chilly_chief_geo, chilly_chief_seg6_anims_06003994, 1.0f, 0.5f, 12.f,
      { 0, 0, 0, N, N, N, N, 3, 1, N } },
    /* (waiting; walking; holding Mario; throwing him; knocked down) */
    { "King Bob-omb", king_bobomb_geo, king_bobomb_seg5_anims_0500FE30, 1.0f, 0.5f, 10.f,
      { 5, 11, 11, N, N, N, N, 9, 2, 1 } },
    /* (the Bob-omb's walk, pink) */
    { "Bob-omb Buddy", bobomb_buddy_geo, bobomb_seg8_anims_0802396C, 1.0f, 0.5f, 12.f,
      { 0, 0, 0, 1, 1, N, N, N, 1, N } },
    /* (its one spin) */
    { "Spindrift", spindrift_geo, spindrift_seg5_anims_05002D68, 1.0f, 0.9f, 12.f,
      { 0, 0, 0, N, N, N, N, N, N, N } },
    /* (looking about; jumping out of its hole; ducking back in for crouching) */
    { "Monty Mole", monty_mole_geo, monty_mole_seg5_anims_05007248, 1.5f, 0.9f, 12.f,
      { 3, 3, 3, 9, 9, N, 1, N, N, N } },
    /* (waiting; hopping off; thrown, for a jump) */
    { "Mips", mips_geo, mips_seg6_anims_06015634, 1.0f, 1.2f, 14.f,
      { 1, 0, 0, 2, 2, N, N, N, N, 0 } },
    /* (its hops: crouching to spring, in the air, landing) */
    { "Moneybag", moneybag_geo, moneybag_seg6_anims_06005E5C, 1.0f, 0.9f, 10.f,
      { 0, 4, 4, 2, 3, N, 1, N, N, N } },
    /* (its one scuttle) */
    { "Scuttlebug", scuttlebug_geo, scuttlebug_seg6_anims_06015064, 1.0f, 0.6f, 12.f,
      { 0, 0, 0, N, N, N, N, N, N, N } },
    /* (rolling (held still, idle); its fling) */
    { "Heave-Ho", heave_ho_geo, heave_ho_seg5_anims_0501534C, 2.0f, 0.4f, 10.f,
      { 0, 0, 0, N, N, N, N, 1, N, N } },
    /* (its throw for an attack) */
    { "Mr. Blizzard", mr_blizzard_geo, snowman_seg5_anims_0500D118, 1.0f, 0.4f, 12.f,
      { 0, 0, 0, N, N, N, N, 1, N, N } },
    /* (his stand and slow gait; charging for a run; in the air; looking down to crouch; breathing fire his attack; hit
     * by a mine) */
    { "Bowser", bowser_geo, bowser_seg6_anims_06057690, 1.f, 0.7f, 8.f,
      { 12, 13, 19, 9, 9, N, 14, 6, 25, 13 } },
    /* (its stomp, for walking; its slam, an attack) */
    { "Whomp", whomp_geo, whomp_seg6_anims_06020A04, 1.f, 0.4f, 6.f,
      { 0, 0, 0, N, N, N, N, 1, N, N } },
    { "King Whomp", whomp_geo, whomp_seg6_anims_06020A04, 2.f, 0.3f, 6.f,
      { 0, 0, 0, N, N, N, N, 1, N, N } },
    /* (no animations: it hops) */
    { "Thwomp", thwomp_geo, NULL, 1.4f, 0.3f, 12.f,
      { N, N, N, N, N, N, N, N, N, N }, 40.f, 0 },
    /* (chomping all the while, bounding along) */
    { "Chain Chomp", chain_chomp_geo, chain_chomp_seg6_anims_06025178, 2.f, 0.6f, 12.f,
      { 0, 0, 0, 0, 0, N, N, 0, N, 0 }, 60.f, 0x800 },
    /* (asleep; biting its attack; hit; hopping along in its pot) */
    { "Piranha Plant", piranha_plant_geo, piranha_plant_seg6_anims_0601C31C, 1.f, 0.5f, 12.f,
      { 8, 8, 8, N, N, N, N, 0, 2, N }, 30.f, 0x400 },
};
#undef N
/* Each one's height standing idle at its natural size (game units, measured by tests/character_test.c), for its figure */
#define UNITY_CHARACTER_HEIGHTS 145, 115, 117, 110, 199, 213, 137, 99, 73, 291, 297, 163, 192, 368, 117, 195, 160, 87, 96, 99, \
    182, 217, 446, 444, 887, 462, 576, 156
/* (and how far below where it is its feet are, a fraction of its height: Monty Mole's in its hole, Chain Chomp's middle
 * where it is; Mips hopping, left as it is) */
#define UNITY_CHARACTER_FEET 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.45f, 0, 0, 0, 0, 0.13f, 0, 0, 0, 0, 0.5f, 0
#define UNITY_CHARACTERS ((int) (sizeof(unity_characters) / sizeof(unity_characters[0])))

/* (rendering_graph_node.c) While set, what's drawn is dropped; 2, all but shadows */
int unity_character_drop;

static const struct UnityCharacter *unity_character_current(void) {
    unsigned int c = gUnityOptions[UNITY_OPT_CHARACTER];
    return c > 0 && c < (unsigned int) UNITY_CHARACTERS ? &unity_characters[c] : NULL;
}

/* Has a model a shadow of its own? */
static int unity_character_has_shadow(struct GraphNode *node) {
    struct GraphNode *first = node;
    if (!node) return 0;
    do {
        if (node->type == GRAPH_NODE_TYPE_SHADOW || unity_character_has_shadow(node->children)) return 1;
        node = node->next;
    } while (node && node != first);
    return 0;
}
static s8 unity_character_shadows[UNITY_CHARACTERS];  /* (1 its own, -1 none: Mario's kept) */

/* Its model, built once (the first time it's wanted) into memory of its own */
static struct GraphNode *unity_character_model(int c) {
    static struct GraphNode *models[UNITY_CHARACTERS];
    static struct AllocOnlyPool pools[UNITY_CHARACTERS];
    if (c <= 0 || c >= UNITY_CHARACTERS || !unity_characters[c].geo) return NULL;
    if (!models[c]) {
        enum { SIZE = 128 * 1024 };
        void *memory = calloc(1, SIZE);
        if (!memory) return NULL;
        struct AllocOnlyPool *pool = &pools[c];
        pool->totalSpace = SIZE;
        pool->usedSpace = 0;
        pool->startPtr = pool->freePtr = memory;
        models[c] = process_geo_layout(pool, (void *) unity_characters[c].geo);
        unity_character_shadows[c] = unity_character_has_shadow(models[c]) ? 1 : -1;
    }
    return models[c];
}

/* What Mario's doing, as the character shows it */
static int unity_character_state(const struct MarioState *m) {
    u32 a = m->action;
    switch (a) {
        case ACT_BACKWARD_GROUND_KB: case ACT_FORWARD_GROUND_KB: case ACT_HARD_BACKWARD_GROUND_KB:
        case ACT_HARD_FORWARD_GROUND_KB: case ACT_SOFT_BACKWARD_GROUND_KB: case ACT_SOFT_FORWARD_GROUND_KB:
        case ACT_BACKWARD_AIR_KB: case ACT_FORWARD_AIR_KB: case ACT_HARD_BACKWARD_AIR_KB: case ACT_HARD_FORWARD_AIR_KB:
        case ACT_THROWN_BACKWARD: case ACT_THROWN_FORWARD: case ACT_BURNING_JUMP: case ACT_BURNING_FALL:
        case ACT_BURNING_GROUND: case ACT_SHOCKED: case ACT_LAVA_BOOST: case ACT_ELECTROCUTION:
        case ACT_GROUND_BONK: case ACT_BACKWARD_WATER_KB: case ACT_FORWARD_WATER_KB:
            return UNITY_CHAR_HURT;
        case ACT_PUNCHING: case ACT_MOVE_PUNCHING: case ACT_JUMP_KICK: case ACT_DIVE: case ACT_SLIDE_KICK:
        case ACT_SLIDE_KICK_SLIDE: case ACT_GROUND_POUND: case ACT_GROUND_POUND_LAND: case ACT_DIVE_SLIDE:
            return UNITY_CHAR_ATTACK;
        case ACT_CROUCHING: case ACT_START_CROUCHING: case ACT_STOP_CROUCHING: case ACT_CROUCH_SLIDE:
        case ACT_START_CRAWLING: case ACT_CRAWLING: case ACT_STOP_CRAWLING:
            return UNITY_CHAR_CROUCH;
    }
    if (m->heldObj) return UNITY_CHAR_CARRY;
    switch (a & ACT_GROUP_MASK) {
        case ACT_GROUP_SUBMERGED: return UNITY_CHAR_SWIM;
        case ACT_GROUP_AIRBORNE: return m->vel[1] > 0 ? UNITY_CHAR_JUMP : UNITY_CHAR_FALL;
        case ACT_GROUP_MOVING: return m->forwardVel > 22.f ? UNITY_CHAR_RUN : m->forwardVel > 0.5f ? UNITY_CHAR_WALK : UNITY_CHAR_IDLE;
    }
    return UNITY_CHAR_IDLE;
}

/* Its animation for a state (falling back to the next best), or -1 */
static int unity_character_anim(const struct UnityCharacter *c, int state) {
    while (state >= 0) {
        if (c->anim[state] != UNITY_CHAR_NONE) return c->anim[state];
        state = UNITY_CHARACTER_FALLBACK[state];
    }
    return -1;
}

/* Its animation now, and how fast (animInfo: unk38) */
/* A character's animation i, as drawn in Mario's place: its own up and down kept, but not its travel across (Toad's
 * and Peach's walks are their cutscenes', walking off along a path: where it goes is where Mario goes) */
static struct Animation *unity_character_animation(int which, int i) {
    enum { MOST = 32 };
    static struct Animation copies[UNITY_CHARACTERS][MOST];
    const struct UnityCharacter *c = &unity_characters[which];
    if (i < 0 || i >= MOST || !c->anims || !c->anims[i]) return NULL;
    struct Animation *a = &copies[which][i];
    if (!a->values) {
        *a = *(struct Animation *) segmented_to_virtual((void *) c->anims[i]);
        a->flags |= ANIM_FLAG_HOR_TRANS;  /* (the vertical translation alone: geo_set_animation_globals) */
    }
    return a;
}

/* Each Mario drawn as the character keeps its own animation and hop between frames: the first Mario, then the extra
 * Marios (unity_marios.inc.h: the chest's, and Mario 128's on the disc stage) by their slots */
static struct UnityCharacterBody {
    struct GraphNodeObject_sub info;
    Vec3f prevScale;
    u32 prevScaleTime;
    int drawn;       /* (which character's animation that is, from 1) */
    float phase;     /* (a hopper's: how far through its hop) */
    u32 last;
} unity_character_bodies[1 + UNITY_EXTRA_MARIOS];

static void unity_character_play(struct UnityCharacterBody *b, int which, const struct UnityCharacter *c,
                                 const struct MarioState *m) {
    struct GraphNodeObject_sub *info = &b->info;
    if (b->drawn != which + 1) {
        memset(info, 0, sizeof(*info));
        b->drawn = which + 1;
    }
    int state = unity_character_state(m);
    struct Animation *anim = unity_character_animation(which, unity_character_anim(c, state));
    if (!anim) { info->curAnim = NULL; return; }
    float speed = 1.f;
    if (state == UNITY_CHAR_WALK || state == UNITY_CHAR_RUN || state == UNITY_CHAR_CARRY) {
        speed = m->forwardVel / c->pace;
        if (speed < 0.3f) speed = 0.3f;
        if (speed > 3.f) speed = 3.f;
    } else if (state == UNITY_CHAR_IDLE && c->anim[UNITY_CHAR_IDLE] == c->anim[UNITY_CHAR_WALK]) {
        speed = 0.f;  /* (its walk, held still) */
    }
    s32 accel = (s32) (speed * 0x10000);
    if (accel < 1) accel = 1;
    if (info->curAnim != anim) {
        info->curAnim = anim;
        info->animYTrans = 0;
        info->animAccel = accel;
        info->animFrameAccelAssist = (anim->unk04 << 16) + ((anim->flags & ANIM_FLAG_FORWARD) ? accel : -accel);
        info->animFrame = anim->unk04 + ((anim->flags & ANIM_FLAG_FORWARD) ? 1 : -1);
    }
    info->animAccel = accel;
}

/* One with no legs hops as it goes, leaning into it: how high now, and how far over */
static void unity_character_hop(struct UnityCharacterBody *b, const struct UnityCharacter *c,
                                const struct MarioState *m, Vec3f pos, Vec3s angle) {
    if (c->hop <= 0) return;
    int state = unity_character_state(m);
    int going = state == UNITY_CHAR_WALK || state == UNITY_CHAR_RUN || state == UNITY_CHAR_CARRY;
    if (gGlobalTimer != b->last) {  /* (once a step, however often it's drawn) */
        b->last = gGlobalTimer;
        b->phase = going ? b->phase + m->forwardVel / (c->pace * 8.f) : 0;
        if (b->phase > 1.f) b->phase -= (int) b->phase;
    }
    if (!going) return;
    pos[1] += c->hop * sins((s16) (b->phase * 0x8000));
    float run = m->forwardVel / 32.f;
    angle[0] += (s16) (c->lean * (run > 1.f ? 1.f : run));
}

/* (rendering_graph_node.c, geo_process_object) Mario drawn as the character, and every extra Mario too (the chest's,
 * Mario 128's): 1 if it was, else 0 for the game's own */
int unity_character_draw(struct Object *node, void (*process)(struct Object *)) {
    const struct UnityCharacter *c = unity_character_current();
    if (!c || !node) return 0;
    struct UnityCharacterBody *b;
    const struct MarioState *m;
    struct UnityMario *u = unity_mario_slot(node);
    if (node == gMarioObject && !unity_marios_drawing) {
        b = &unity_character_bodies[0];
        m = &gMarioStates[0];
    } else if (u) {
        b = &unity_character_bodies[1 + (u - unity_marios)];
        m = &u->m;
    } else {
        return 0;
    }
    int which = (int) (c - unity_characters);
    struct GraphNode *model = unity_character_model(which);
    if (!model) return 0;
    struct GraphNodeObject before = node->header.gfx;
    unity_character_drop = unity_character_shadows[which] < 0 ? 2 : 1;  /* (none of its own: Mario's shadow kept) */
    process(node);
    unity_character_drop = 0;
    struct GraphNodeObject mario = node->header.gfx;

    node->header.gfx = before;
    node->header.gfx.sharedChild = model;
    unity_character_play(b, which, c, m);
    unity_character_hop(b, c, m, node->header.gfx.pos, node->header.gfx.angle);
    node->header.gfx.unk38 = b->info;
    vec3f_copy(node->header.gfx.prevScale, b->prevScale);
    node->header.gfx.prevScaleTimestamp = b->prevScaleTime;
    node->header.gfx.scale[0] = before.scale[0] * c->scale;
    node->header.gfx.scale[1] = before.scale[1] * c->scale;
    node->header.gfx.scale[2] = before.scale[2] * c->scale;
    static u32 fields[sizeof(node->rawData) / sizeof(u32)];
    memcpy(fields, &node->rawData, sizeof(fields));
    memset(&node->rawData, 0, sizeof(fields));
    node->oOpacity = 255;
    process(node);
    memcpy(&node->rawData, fields, sizeof(fields));
    b->info = node->header.gfx.unk38;
    vec3f_copy(b->prevScale, node->header.gfx.prevScale);
    b->prevScaleTime = node->header.gfx.prevScaleTimestamp;

    node->header.gfx = mario;
    return 1;
}

/* Is it the first Mario's, or an extra Mario's (the chest's, Mario 128's)? */
static int unity_character_mario(const struct MarioState *m) {
    if (m == &gMarioStates[0]) return 1;
    for (int i = 0; i < UNITY_EXTRA_MARIOS; i++) if (m == &unity_marios[i].m) return 1;
    return 0;
}

/* (mario.c, set_mario_action_airborne) Every Mario's jumps (yours and the extra ones'), as high as the character jumps */
void unity_character_jump(struct MarioState *m, u32 action) {
    const struct UnityCharacter *c = unity_character_current();
    if (!c || !unity_character_mario(m) || c->jump == 1.f) return;
    switch (action) {
        case ACT_JUMP: case ACT_HOLD_JUMP: case ACT_DOUBLE_JUMP: case ACT_TRIPLE_JUMP: case ACT_FLYING_TRIPLE_JUMP:
        case ACT_BACKFLIP: case ACT_SIDE_FLIP: case ACT_LONG_JUMP: case ACT_WALL_KICK_AIR: case ACT_TOP_OF_POLE_JUMP:
        case ACT_STEEP_JUMP: case ACT_RIDING_SHELL_JUMP: case ACT_WATER_JUMP: case ACT_HOLD_WATER_JUMP:
            if (m->vel[1] > 0) m->vel[1] *= sqrtf(c->jump);
            break;
    }
}

/* For the host: who's played as (and to set it), how many there are, and each one's name */
EXPORT int sm64unity_character(int which) {
    if (which >= 0 && which < UNITY_CHARACTERS) gUnityOptions[UNITY_OPT_CHARACTER] = (unsigned int) which;
    if (gUnityOptions[UNITY_OPT_CHARACTER] >= (unsigned int) UNITY_CHARACTERS) gUnityOptions[UNITY_OPT_CHARACTER] = 0;
    return (int) gUnityOptions[UNITY_OPT_CHARACTER];
}
EXPORT int sm64unity_character_count(void) { return UNITY_CHARACTERS; }
EXPORT const char *sm64unity_character_name(int which) {
    return which >= 0 && which < UNITY_CHARACTERS ? unity_characters[which].name : NULL;
}

/* ---------------------------------------------------------------- Figures, for the host's character button
 * Small figures of the characters, drawn in the room where the host puts them (sm64unity_figures: the room's game
 * units, as the treasure chest is), each playing its idle animation; Mario's moving as Mario does. Like the chest's
 * parts they're objects that do nothing (bhvStaticObject), tagged 4 (unity_graph_tag), untouched by the hands
 * (unity_object_usable); made again when a level's objects go, gone when hidden. */
#define UNITY_FIGURES 40
static struct { int c; float pos[3]; s16 yaw; float height; } unity_figure_poses[UNITY_FIGURES];
static int unity_figure_count;
static struct Object *unity_figure_objects[UNITY_FIGURES];
static int unity_figure_chars[UNITY_FIGURES];

/* Each one's height at its natural size (game units, standing idle), to draw its figure as tall as the host asks */
static float unity_character_height(int c) {
    static const float heights[] = { UNITY_CHARACTER_HEIGHTS };
    return c >= 0 && c < (int) (sizeof(heights) / sizeof(heights[0])) && heights[c] > 1.f ? heights[c] : 160.f;
}

static struct GraphNode *unity_figure_model(int c) {
    return c == 0 ? gLoadedGraphNodes[MODEL_MARIO] : unity_character_model(c);
}

static int unity_figure_alive(int i) {
    struct Object *o = unity_figure_objects[i];
    return o && (o->activeFlags & ACTIVE_FLAG_ACTIVE) && o->behavior == segmented_to_virtual(bhvStaticObject)
        && o->header.gfx.sharedChild == unity_figure_model(unity_figure_chars[i]);
}
int unity_figure(struct Object *o) {
    if (!o) return 0;
    for (int i = 0; i < UNITY_FIGURES; i++) if (unity_figure_objects[i] == o) return unity_figure_alive(i);
    return 0;
}

/* (unity_chest_frame, at the start of the objects' frame) Made, moved or gone */
static void unity_figures_frame(void) {
    for (int i = 0; i < UNITY_FIGURES; i++) {
        struct Object *o = unity_figure_objects[i];
        if (o && !unity_figure_alive(i)) {
            if (o->activeFlags & ACTIVE_FLAG_ACTIVE && o->behavior == segmented_to_virtual(bhvStaticObject)) obj_mark_for_deletion(o);
            o = unity_figure_objects[i] = NULL;
        }
        int c = i < unity_figure_count ? unity_figure_poses[i].c : -1;
        if (o && unity_figure_chars[i] != c) { obj_mark_for_deletion(o); o = unity_figure_objects[i] = NULL; }
        if (c < 0 || c >= UNITY_CHARACTERS || !gMarioObject) {
            if (o) obj_mark_for_deletion(o);
            unity_figure_objects[i] = NULL;
            continue;
        }
        int made = 0;
        if (!o) {
            struct GraphNode *model = unity_figure_model(c);
            if (!model || !(o = spawn_object(gMarioObject, MODEL_NONE, bhvStaticObject))) continue;
            o->header.gfx.sharedChild = model;
            o->parentObj = o;
            o->oRoom = -1;
            o->oOpacity = 255;
            unity_figure_objects[i] = o;
            unity_figure_chars[i] = c;
            made = 1;
        }
        /* (its idle animation, going round; Mario's, his own as he plays) */
        struct GraphNodeObject_sub *info = &o->header.gfx.unk38;
        if (c == 0) {
            if (info->curAnim != gMarioObject->header.gfx.unk38.curAnim) *info = gMarioObject->header.gfx.unk38;
        } else {
            const struct UnityCharacter *ch = &unity_characters[c];
            struct Animation *anim = unity_character_animation(c, unity_character_anim(ch, UNITY_CHAR_IDLE));
            if (info->curAnim != anim) {
                memset(info, 0, sizeof(*info));
                info->curAnim = anim;
                if (anim) {
                    info->animAccel = 0x10000;
                    info->animFrameAccelAssist = (anim->unk04 << 16) + ((anim->flags & ANIM_FLAG_FORWARD) ? 0x10000 : -0x10000);
                    info->animFrame = anim->unk04 + ((anim->flags & ANIM_FLAG_FORWARD) ? 1 : -1);
                }
            }
        }
        float *p = unity_figure_poses[i].pos;
        float natural = c == 0 ? 1.f : unity_characters[c].scale;
        static const float feet[] = { UNITY_CHARACTER_FEET };
        float s = natural * unity_figure_poses[i].height / unity_character_height(c);
        float lift = c < (int) (sizeof(feet) / sizeof(feet[0])) ? feet[c] * unity_figure_poses[i].height : 0;
        o->oPosX = p[0]; o->oPosY = p[1] + lift; o->oPosZ = p[2];
        o->oFaceAngleYaw = o->oMoveAngleYaw = unity_figure_poses[i].yaw;
        o->oFaceAnglePitch = o->oFaceAngleRoll = 0;
        obj_scale(o, s);
        o->header.gfx.pos[0] = o->oPosX; o->header.gfx.pos[1] = o->oPosY; o->header.gfx.pos[2] = o->oPosZ;
        vec3s_set(o->header.gfx.angle, 0, o->oFaceAngleYaw, 0);
        o->header.gfx.node.flags |= GRAPH_RENDER_ACTIVE;
        if (made) unity_skip_object_interpolation(o);
    }
}

/* The host's figures: count of them, 6 floats each: which character, where its feet are (the room's game units),
 * which way it faces (radians, as the chest's yaw), and how tall (game units). 0 hides them all */
EXPORT void sm64unity_figures(const float *poses, int count) {
    if (count < 0 || !poses) count = 0;
    if (count > UNITY_FIGURES) count = UNITY_FIGURES;
    for (int i = 0; i < count; i++) {
        const float *f = poses + i * 6;
        unity_figure_poses[i].c = (int) f[0];
        unity_figure_poses[i].pos[0] = f[1]; unity_figure_poses[i].pos[1] = f[2]; unity_figure_poses[i].pos[2] = f[3];
        unity_figure_poses[i].yaw = (s16) (f[4] * (32768.f / (float) M_PI));
        unity_figure_poses[i].height = f[5];
    }
    unity_figure_count = count;
}
