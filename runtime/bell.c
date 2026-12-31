/* The bell herds the animals (bellherd): ringing it in the barn, every cow and sheep there walks
 * out through the door to the farm; ringing it on the farm, every one there walks in.
 *
 * The animals are the 20 records of 184 bytes at 800749F4: +48 their area's kind (5 the barn, 1
 * the farm), +52 the flags, +56 / +64 the x / z, +88 / +96 where they walk to, +178 nonzero when
 * they may not be led out. The bell asks each one in the player's area whether it heard
 * (800E1654 for the cows, 800DFA7C for the sheep): a roll of 200 under its +22 (v0 back at
 * 800E169C / 800DFAC4); if so it takes the player's position as its goal and the flag 0x2000
 * (walking to it; 800E16E4 / 800DFB0C store it). Its walk (800D12B8) stops once near the goal on
 * one axis (800D1CFC: within the halfword at 80123754 both ways and 50 on one), and at each step
 * asks the doors (800D2B40): with the flag 0x04000000 (a push sets it, 800E0280) the door table at 80122D8C (kind 0: the barn's two doors, 28 bytes
 * each: +0 / +8 x from / to, +4 / +12 z, +16 the area from, +18 to, +20 / +24 where it lands)
 * takes it through to the other area (stored before 800D2CCC / 800D2D0C).
 *
 * With bellherd every animal hears, its goal is the front of the door (where the way in lands
 * one), then straight through the door's box, with 0x04000000 set; it takes the straight way
 * (sprites.c, as a sprite at work) and does not stop on the way. Through the door it does not
 * land on the others: in the barn on the spot it left from, else (or taken) on the first free
 * spot of a grid away from the door. One that comes no nearer for BELL_TIMEOUT frames stays.
 *
 * With animalcare (this mod's) the ones that hear come by the shortest way round what stands there (path.c), the
 * faster the more they like the player (6 a frame is the game's walk, 18 its run), and do not stop to graze; the
 * chickens hear it too (the game sends the bell to the cows and sheep alone: its table has nothing for a chicken). */
#include "psx.h"
#include "psx_recomp.h"
#include <stdint.h>

#define ANIMALS 0x800749F4u
#define ANIMAL_SIZE 184u
#define ANIMAL_COUNT 20u
#define DOORS 0x80122D8Cu
#define DOOR_SIZE 28u
#define AREA_KIND 0x800A0466u
#define FARM_KIND 1
#define BARN_KIND 5
#define WALKING_TO 0x2000u
#define MAY_PASS 0x04000000u
#define BELL_TIMEOUT 1200        /* frames (20 s) without coming PROGRESS nearer: held up, it stays */
#define PROGRESS 50
#define GRID_STEP 300
#define FRONT_NEAR 100
#define SPOT_NEAR 200
#define HENS 0x800742ECu
#define HEN_SIZE 180u
#define HEN_COUNT 10u
#define HEN 265
#define WALKERS_N BELL_WALKERS   /* the cows and sheep, then the chickens */
#define HEARTS 22u
#define ACTION 38u
#define WALK 18u                 /* the action of walking about */
#define HEN_ACTION 0x800E2824u   /* gives a chicken an action */
#define RANDOM 0x80012A34u
#define CARRIED 0x20000u         /* in the player's arms */
#define CLOSE 700
#define CLOSE_WAIT 90
#define BELL_AT 0x80071B00u      /* where the player stands, what the cows take for their goal */
#define SLOWEST 9u
#define FASTEST 20u

enum { NOT_LED, TO_FRONT, THROUGH, CALLED };
static int led[WALKERS_N];               /* led to the door by the bell (to its front, then through) */
static uint64_t led_since[WALKERS_N];    /* ... nearer to its goal since */
static int32_t best_left[WALKERS_N];
static int had_spot[ANIMAL_COUNT];          /* where each left the barn from */
static int32_t spot_x[ANIMAL_COUNT], spot_z[ANIMAL_COUNT];

static int index_of(uint32_t a) {
    if (a - HENS < HEN_SIZE * HEN_COUNT) return (a - HENS) % HEN_SIZE ? -1 : (int)(ANIMAL_COUNT + (a - HENS) / HEN_SIZE);
    uint32_t o = a - ANIMALS;
    if (o >= ANIMAL_SIZE * ANIMAL_COUNT || o % ANIMAL_SIZE) return -1;
    return (int)(o / ANIMAL_SIZE);
}

/* the barn's door out of this area (its entry in the table, 0 if none) */
static uint32_t door_from(int kind) {
    for (uint32_t e = 0; e < 2; e++)
        if ((int16_t)MEM_R16(DOORS + e * DOOR_SIZE + 16) == kind) return DOORS + e * DOOR_SIZE;
    return 0;
}

/* in front of the way out of this area: where the way in lands one (the barn's walls stand by
 * the door's box, so the box's middle is not reached straight) */
static int front_of_door(int32_t *x, int32_t *z) {
    uint32_t out = door_from((int16_t)MEM_R16(AREA_KIND));
    if (!out) return 0;
    uint32_t in = door_from((int16_t)MEM_R16(out + 18));
    if (!in) return 0;
    *x = (int32_t)MEM_R32(in + 20);
    *z = (int32_t)MEM_R32(in + 24);
    return 1;
}

static void bell_called(int i, uint32_t a);

static int herding(uint32_t a) {
    if (!g_cfg.bellherd || g_view2_run || index_of(a) >= (int)ANIMAL_COUNT) return 0;
    int kind = (int16_t)MEM_R16(AREA_KIND);
    if (kind != FARM_KIND && kind != BARN_KIND) return 0;
    if ((int16_t)MEM_R16(a + 48) != kind || MEM_R16(a + 178)) return 0;
    return door_from(kind) != 0;
}

/* v0 at 800E169C / 800DFAC4 (s0 the animal, v1 its +22): the roll; under v1 = heard */
uint32_t bell_heard(CPU *c, uint32_t roll) {
    uint32_t a = c->r[16];
    if (index_of(a) < 0 || !herding(a)) return roll;
    return c->r[3] - 1;
}

/* one that heard comes to where the player rang it */
static void bell_called(int i, uint32_t a) {
    if (!g_cfg.animalcare || g_view2_run) return;
    led[i] = CALLED;
    led_since[i] = frame_count();
    best_left[i] = INT32_MAX;
    path_to(a, (int32_t)MEM_R32(a + 88), (int32_t)MEM_R32(a + 96));
}

/* the bell rings (800D2764 with a0 = 0): the grown chickens where the player is, by the roll of the cows */
void bell_rung(CPU *c) {
    if (c->r[4] != 0 || !g_cfg.animalcare || g_view2_run) return;
    for (uint32_t i = 0; i < HEN_COUNT; i++) {
        uint32_t a = HENS + i * HEN_SIZE;
        if (MEM_R16(a) != HEN || MEM_R16(a + 48) != MEM_R16(AREA_KIND) || (MEM_R32(a + 52) & CARRIED)) continue;
        if ((int32_t)between_call(c, RANDOM, 200, 0) >= (int16_t)MEM_R16(a + HEARTS)) continue;
        for (uint32_t k = 0; k < 16; k += 4) MEM_W32(a + 88 + k, MEM_R32(BELL_AT + k));
        MEM_W32(a + 52, MEM_R32(a + 52) | WALKING_TO);
        between_call(c, HEN_ACTION, a, WALK);
        bell_called((int)(ANIMAL_COUNT + i), a);
    }
}

static int coming(uint32_t a) {
    int i = index_of(a);
    if (i < 0 || !led[i] || g_view2_run || !g_cfg.animalcare) return 0;
    return (MEM_R32(a + 52) & WALKING_TO) != 0;
}

/* a walk (800D12B8: a0 who, a1 how fast) */
void bell_speed(CPU *c) {
    uint32_t a = c->r[4];
    if (!coming(a)) return;
    int32_t hearts = (int16_t)MEM_R16(a + HEARTS);
    uint32_t v = SLOWEST + (FASTEST - SLOWEST) * (uint32_t)(hearts < 0 ? 0 : hearts > 255 ? 255 : hearts) / 255u;
    if (v > c->r[5]) c->r[5] = v;
}

/* what it does next, drawn from 9 while it walks to a goal (800DF460 the cows', 800E1030 the sheep's, 800E2B7C the
 * chickens'; s0 it): 1 to 3 are to stand, to graze, to lie down, else it walks */
uint32_t bell_no_rest(CPU *c, uint32_t draw) { return coming(c->r[16]) ? 5u : draw; }

/* the goal just taken (800E16E4 / 800DFB0C, s0 the animal): the door instead */
void bell_sent(CPU *c) {
    uint32_t a = c->r[16];
    int i = index_of(a);
    int32_t x, z;
    if (i < 0) return;
    if (!herding(a)) { bell_called(i, a); return; }
    if (!front_of_door(&x, &z)) return;
    if (g_cfg.animalcare) path_to(a, x, z);
    MEM_W32(a + 88, (uint32_t)x);
    MEM_W32(a + 96, (uint32_t)z);
    MEM_W32(a + 52, MEM_R32(a + 52) | MAY_PASS);
    led[i] = TO_FRONT;
    led_since[i] = frame_count();
    best_left[i] = INT32_MAX;
    if ((int16_t)MEM_R16(a + 48) == BARN_KIND) {
        had_spot[i] = 1;
        spot_x[i] = (int32_t)MEM_R32(a + 56);
        spot_z[i] = (int32_t)MEM_R32(a + 64);
    }
}

/* the halfword at 80123754 just loaded (800D1D90, s4 the walker): 0 = never near enough, so one
 * led to the door keeps walking till it is through */
uint32_t bell_keep_going(CPU *c, uint32_t near) {
    uint32_t a = c->r[20];
    int i = index_of(a);
    if (i < 0 || !led[i] || g_view2_run) return near;
    if (!(MEM_R32(a + 52) & WALKING_TO)) { led[i] = 0; return near; }
    int32_t gx = (int32_t)MEM_R32(a + 88) - (int32_t)MEM_R32(a + 56), gz = (int32_t)MEM_R32(a + 96) - (int32_t)MEM_R32(a + 64);
    int32_t left = (gx < 0 ? -gx : gx) + (gz < 0 ? -gz : gz);
    if (left < best_left[i] - PROGRESS) { best_left[i] = left; led_since[i] = frame_count(); }
    if (led[i] == CALLED && left < CLOSE && frame_count() > led_since[i] + CLOSE_WAIT) led_since[i] = 0;   /* near him, and others there */
    if (frame_count() > led_since[i] + BELL_TIMEOUT) {       /* held up: stays where it is */
        led[i] = 0;
        MEM_W32(a + 52, MEM_R32(a + 52) & ~(WALKING_TO | MAY_PASS));
        return near;
    }
    if (led[i] == CALLED) return near;
    /* the animal's frame clears 0x04000000 each time (800E0E38, the sheep's 800DF240); a push sets
     * it again before the step, and so does this (the step asks the doors after it) */
    MEM_W32(a + 52, MEM_R32(a + 52) | MAY_PASS);
    int32_t x, z;
    if (led[i] == TO_FRONT && front_of_door(&x, &z)) {
        int32_t dx = (int32_t)MEM_R32(a + 56) - x, dz = (int32_t)MEM_R32(a + 64) - z;
        if (dx > -FRONT_NEAR && dx < FRONT_NEAR && dz > -FRONT_NEAR && dz < FRONT_NEAR) {
            uint32_t d = door_from((int16_t)MEM_R16(AREA_KIND));         /* then straight through */
            MEM_W32(a + 96, (uint32_t)(((int32_t)MEM_R32(d + 4) + (int32_t)MEM_R32(d + 12)) / 2));
            led[i] = THROUGH;
            best_left[i] = INT32_MAX;
        }
    }
    return 0;
}

/* the walk's way (sprites.c, sprite_walk_way): a led animal takes the straight way to its goal,
 * as a sprite at work does (the game's own picks wander round about) */
int bell_walker(uint32_t rec) {
    int i = index_of(rec);
    if (i < 0 || g_view2_run || !led[i]) return -1;
    return i;
}

/* no other animal in that area stands within SPOT_NEAR of x, z */
static int spot_free(int self, int kind, int32_t x, int32_t z) {
    for (uint32_t j = 0; j < ANIMAL_COUNT; j++) {
        uint32_t b = ANIMALS + j * ANIMAL_SIZE;
        if ((int)j == self || (int16_t)MEM_R16(b + 48) != kind) continue;
        int32_t dx = (int32_t)MEM_R32(b + 56) - x, dz = (int32_t)MEM_R32(b + 64) - z;
        if (dx > -SPOT_NEAR && dx < SPOT_NEAR && dz > -SPOT_NEAR && dz < SPOT_NEAR) return 0;
    }
    return 1;
}

/* through the door (800D2CCC / 800D2D0C, s1 the animal, +48 its new area, +56 / +64 the landing) */
void bell_through(CPU *c) {
    uint32_t a = c->r[17];
    int i = index_of(a);
    if (i < 0 || !led[i] || g_view2_run) return;
    led[i] = 0;
    int kind = (int16_t)MEM_R16(a + 48);
    if (kind == BARN_KIND && had_spot[i] && spot_free(i, kind, spot_x[i], spot_z[i])) {
        MEM_W32(a + 56, (uint32_t)spot_x[i]);
        MEM_W32(a + 64, (uint32_t)spot_z[i]);
        return;
    }
    /* a grid away from the door it came through (the way back's box): 5 across, then a row
     * further; the first spot no other animal there stands on */
    uint32_t back = door_from(kind);
    if (!back) return;
    int32_t x = (int32_t)MEM_R32(a + 56), z = (int32_t)MEM_R32(a + 64);
    int32_t door_z = ((int32_t)MEM_R32(back + 4) + (int32_t)MEM_R32(back + 12)) / 2;
    int away_z = z > door_z ? 1 : -1;
    /* across: on the farm both ways of the landing (open grass, measured 700..2700), in the barn
     * towards its middle (the landing is by its right wall) */
    static const int farm_cols[5] = { 0, 1, -1, 2, 3 };
    for (int n = 0; n < (int)ANIMAL_COUNT; n++) {
        int col = kind == BARN_KIND ? -(n % 5) : farm_cols[n % 5];
        int32_t sx = x + col * GRID_STEP, sz = z + away_z * (n / 5) * GRID_STEP;
        if (!spot_free(i, kind, sx, sz)) continue;
        MEM_W32(a + 56, (uint32_t)sx);
        MEM_W32(a + 64, (uint32_t)sz);
        return;
    }
}
