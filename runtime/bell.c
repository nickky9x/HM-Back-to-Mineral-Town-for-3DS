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
 * With animalcare (this mod's) all of them hear it and go by the shortest way round what stands there (path.c), the
 * faster the more they like the player (6 a frame is the game's walk, 18 its run), and do not stop to graze; the
 * chickens hear it too (the game sends the bell to the cows and sheep alone: its table has nothing for a chicken), for
 * the coop's door. Rung on the farm with none outside, they all come out. That is the Mystrile bell's with the button that
 * whistles for the horse; ringing either bell calls to the player those who are where he is. */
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
#define TOOL_HAND 0x80071A84u
#define BELL 29
#define COOP_KIND 4
#define COOP_OUT_X (-5597)       /* before the coop's door on the farm (it opens at -5952, -7056) */
#define COOP_OUT_Z (-6978)
#define COOP_IN_X 1619           /* where one comes in */
#define COOP_IN_Z (-1255)
#define OUT_EVERY 25
#define A_SHEEP 0x10000u
#define AWAY 0x400u              /* with somebody else, or at a festival */
#define DEAD 0x100u
#define COW_ASKED 0x800DF010u    /* these two give a cow, a sheep an event: 11 the bell's */
#define SHEEP_ASKED 0x800E0C24u
#define BELL_EVENT 11u
#define SLOWEST 9u
#define FASTEST 20u

enum { NOT_LED, TO_FRONT, THROUGH, CALLED };
static int led[WALKERS_N];               /* led to the door by the bell (to its front, then through) */
static uint64_t led_since[WALKERS_N];    /* ... nearer to its goal since */
static int32_t best_left[WALKERS_N];
static int had_spot[ANIMAL_COUNT];          /* where each left the barn from */
static int32_t spot_x[ANIMAL_COUNT], spot_z[ANIMAL_COUNT];

static uint32_t stuck;                      /* did not get to the door: not counted as outside (call_out) */

static int index_of(uint32_t a) {
    if (a - HENS < HEN_SIZE * HEN_COUNT) return (a - HENS) % HEN_SIZE ? -1 : (int)(ANIMAL_COUNT + (a - HENS) / HEN_SIZE);
    uint32_t o = a - ANIMALS;
    if (o >= ANIMAL_SIZE * ANIMAL_COUNT || o % ANIMAL_SIZE) return -1;
    return (int)(o / ANIMAL_SIZE);
}

static uint32_t record(int i) { return i < (int)ANIMAL_COUNT ? ANIMALS + (uint32_t)i * ANIMAL_SIZE : HENS + ((uint32_t)i - ANIMAL_COUNT) * HEN_SIZE; }

/* the barn's door out of this area (its entry in the table, 0 if none) */
static uint32_t door_from(int kind) {
    for (uint32_t e = 0; e < 2; e++)
        if ((int16_t)MEM_R16(DOORS + e * DOOR_SIZE + 16) == kind) return DOORS + e * DOOR_SIZE;
    return 0;
}

/* in front of the way out of this area: where the way in lands one (the barn's walls stand by
 * the door's box, so the box's middle is not reached straight) */
static int front_of_door(int hen, int32_t *x, int32_t *z) {
    if (hen) {
        *x = MEM_R16(AREA_KIND) == FARM_KIND ? COOP_OUT_X : COOP_IN_X;
        *z = MEM_R16(AREA_KIND) == FARM_KIND ? COOP_OUT_Z : COOP_IN_Z;
        return 1;
    }
    uint32_t out = door_from((int16_t)MEM_R16(AREA_KIND));
    if (!out) return 0;
    uint32_t in = door_from((int16_t)MEM_R16(out + 18));
    if (!in) return 0;
    *x = (int32_t)MEM_R32(in + 20);
    *z = (int32_t)MEM_R32(in + 24);
    return 1;
}

static void bell_called(int i, uint32_t a);
static void sent(uint32_t a);
static int pass(int i, int kind);

static uint32_t coming_out;                 /* one bit each: put outside one after the other */
static int calling;                         /* the ring asks them to the player, not through the doors */
static int herding(uint32_t a) {
    if (g_view2_run || calling || !(g_cfg.bellherd || g_cfg.animalcare)) return 0;
    int kind = (int16_t)MEM_R16(AREA_KIND), hen = index_of(a) >= (int)ANIMAL_COUNT;
    if ((int16_t)MEM_R16(a + 48) != kind) return 0;
    if (hen) return g_cfg.animalcare && (kind == FARM_KIND || kind == COOP_KIND);
    return (kind == FARM_KIND || kind == BARN_KIND) && !MEM_R16(a + 178) && door_from(kind) != 0;
}

/* v0 at 800E169C / 800DFAC4 (s0 the animal, v1 its +22): the roll; under v1 = heard */
uint32_t bell_heard(CPU *c, uint32_t roll) {
    uint32_t a = c->r[16];
    if (coming_out && !g_view2_run) return 0x7FFFu;             /* the others come out: who stands outside stays */
    if (index_of(a) < 0 || !(herding(a) || (g_cfg.animalcare && !g_view2_run))) return roll;
    return c->r[3] - 1;
}

/* put through a door at once: the chickens (the game has no door for them), and who comes out while the player is on
 * the farm; to the first free spot of the ground before that door. 0: no room */
static int spot_free(int self, int kind, int32_t x, int32_t z);
static int pass(int i, int kind) {
    static const struct { int32_t x, z, dx, dz; int across, rows; } GROUND[3] = {
        { 1240, 2600, 330, -330, 5, 4 }, { COOP_OUT_X, COOP_OUT_Z, 330, 330, 3, 4 }, { 1240, -1255, -330, -330, 5, 2 } };   /* the barn's door, the coop's, inside it */
    int hen = i >= (int)ANIMAL_COUNT, g = !hen ? 0 : kind == FARM_KIND ? 1 : 2;
    uint32_t a = record(i);
    led[i] = 0;
    for (int n = 0; n < GROUND[g].across * GROUND[g].rows; n++) {
        int32_t x = GROUND[g].x + n % GROUND[g].across * GROUND[g].dx, z = GROUND[g].z + n / GROUND[g].across * GROUND[g].dz;
        if (!spot_free(i, kind, x, z)) continue;
        stuck &= ~(1u << i);
        MEM_W16(a + 48, (uint16_t)kind);
        MEM_W32(a + 56, (uint32_t)x);
        MEM_W32(a + 64, (uint32_t)z);
        MEM_W32(a + 52, MEM_R32(a + 52) & ~(WALKING_TO | MAY_PASS));
        MEM_W16(a + 44, 300);                       /* what it does next, now */
        return 1;
    }
    return 0;
}

/* rung on the farm with none of them outside: they come out, one after the other */
static int may_go(int i) {
    uint32_t a = record(i);
    int kind = (int16_t)MEM_R16(a + 48), hen = i >= (int)ANIMAL_COUNT;
    if (!MEM_R16(a) || (MEM_R32(a + 52) & (CARRIED | AWAY | DEAD))) return -1;
    if (hen && MEM_R16(a) != HEN) return -1;
    if (!hen && MEM_R16(a + 178)) return -1;
    return kind;
}
static void call_out(void) {
    coming_out = 0;
    for (int i = 0; i < WALKERS_N; i++) if (may_go(i) == FARM_KIND && !(stuck >> i & 1)) return;
    for (int i = 0; i < WALKERS_N; i++) if (may_go(i) == (i < (int)ANIMAL_COUNT ? BARN_KIND : COOP_KIND)) coming_out |= 1u << i;
}
void bell_tick(void) {
    static uint64_t last;
    if (!coming_out || g_view2_run) return;
    if (MEM_R16(AREA_KIND) != FARM_KIND) { coming_out = 0; return; }
    if (frame_count() < last + OUT_EVERY && frame_count() >= last) return;
    last = frame_count();
    for (int i = 0; i < WALKERS_N; i++) {
        if (!(coming_out >> i & 1)) continue;
        coming_out &= ~(1u << i);
        if (may_go(i) >= 0) pass(i, FARM_KIND);
        return;
    }
}

/* one that heard comes to where the player rang it */
static void bell_called(int i, uint32_t a) {
    if (!g_cfg.animalcare || g_view2_run) return;
    led[i] = CALLED;
    led_since[i] = frame_count();
    best_left[i] = INT32_MAX;
    path_to(a, (int32_t)MEM_R32(a + 88), (int32_t)MEM_R32(a + 96));
}

/* 800D2764: a0 0 the bell rings, 1 the whistle for the dog (L), 2 the horse's (ZL). With animalcare the bell calls all who
 * are where the player is, the chickens too; with the Mystrile bell equipped 2 is a ring that sends them in or out */
static int herd_ring, rung_by_whistle;
static int has_mystrile(void) { return MEM_R16(TOOL_HAND) == NEW_ITEM + ITEM_MYSTRILE_BELL; }
int bell_is_mystrile(void) { return has_mystrile(); }
uint32_t bell_what(uint32_t what) {
    int by_whistle = rung_by_whistle;
    rung_by_whistle = 0;
    if (!g_cfg.animalcare || g_view2_run) return what;
    herd_ring = has_mystrile() && !MEM_R16(0x80071A8Au) && (what == 2 || (!what && by_whistle));
    return herd_ring ? 0 : what;
}
/* The ring's sound (13 of the table at 800495CC, 14 bytes each: +8 the note): the Mystrile's is the same bell, higher */
#define RING_NOTE (0x800495CCu + 13 * 14 + 8)
#define HIGHER 5
static void tune(void) {
    static int was;
    int now = MEM_R16(RING_NOTE);
    if (!was) was = now;
    if (now != was && now != was + HIGHER) return;
    MEM_W16(RING_NOTE, (uint16_t)(was + (has_mystrile() ? HIGHER : 0)));
}
/* 800C73FC (a1 the tool's place): the Mystrile bell is rung as the bell */
uint32_t bell_tool(uint32_t place) {
    tune();
    rung_by_whistle = 0;
    if (MEM_R16(place) != NEW_ITEM + ITEM_MYSTRILE_BELL) return place;
    MEM_W16(0x8001C5B0u, BELL);
    return 0x8001C5B0u;
}
/* entry of 800C70CC (a0 the player, a1 what to do, a2 its picture) from the button that whistles for the horse (back at 800C96D8):
 * with the Mystrile bell at hand he rings that, as 800C7444 has him do */
#define RING_ACT 80u
void bell_for_whistle(CPU *c) {
    if (c->r[31] != 0x800C96D8u || g_view2_run || !g_cfg.animalcare || c->r[4] != 0x80071A00u || !has_mystrile() || MEM_R16(0x80071A8Au)) return;
    tune();
    c->r[5] = RING_ACT;
    c->r[6] = MEM_R16(0x80071A00u + 56);
    MEM_W32(0x80071A00u + 108, MEM_R32(0x80071A00u + 108) | 0x1800u);
    rung_by_whistle = 1;
}
/* 8001FABC from there (back at 800C96F4): the whistle's own sound, 18 */
uint32_t bell_not_whistle(uint32_t sound) { return rung_by_whistle ? 13u : sound; }
void bell_rung(CPU *c) {
    uint32_t what = c->r[4], here = MEM_R16(AREA_KIND);
    if (!g_cfg.animalcare || g_view2_run || what) return;
    calling = !herd_ring;
    if (!calling && here == FARM_KIND) { call_out(); if (coming_out) return; }
    for (uint32_t i = ANIMAL_COUNT; i < (uint32_t)WALKERS_N; i++) {
        uint32_t a = record((int)i);
        if (MEM_R16(a) != HEN || MEM_R16(a + 48) != here || (MEM_R32(a + 52) & CARRIED)) continue;
        for (uint32_t k = 0; k < 16; k += 4) MEM_W32(a + 88 + k, MEM_R32(BELL_AT + k));
        MEM_W32(a + 52, MEM_R32(a + 52) | WALKING_TO);
        between_call(c, HEN_ACTION, a, WALK);
        sent(a);
    }
}

static int coming(uint32_t a) {
    int i = index_of(a);
    if (i < 0 || !led[i] || g_view2_run || !g_cfg.animalcare) return 0;
    return (MEM_R32(a + 52) & WALKING_TO) != 0;
}

/* a walk (800D12B8: a0 who, a1 how fast, a2 what stops it: 0x1 the player, who often stands in the very doorway) */
void bell_speed(CPU *c) {
    uint32_t a = c->r[4];
    if (!coming(a)) return;
    int32_t hearts = (int16_t)MEM_R16(a + HEARTS);
    uint32_t v = SLOWEST + (FASTEST - SLOWEST) * (uint32_t)(hearts < 0 ? 0 : hearts > 255 ? 255 : hearts) / 255u;
    if (v > c->r[5]) c->r[5] = v;
    if (led[index_of(a)] != CALLED) c->r[6] &= ~1u;
}

/* some are on their way through a door: they and the player do not stop or push each other (fixes.c, crop_walk_mask) */
int bell_leading(void) {
    if (!g_cfg.animalcare || g_view2_run) return 0;
    for (int i = 0; i < WALKERS_N; i++) if (led[i] && led[i] != CALLED && coming(record(i))) return 1;
    return 0;
}

/* what it does next, drawn from 9 while it walks to a goal (800DF460 the cows', 800E1030 the sheep's, 800E2B7C the
 * chickens'; s0 it): 1 to 3 are to stand, to graze, to lie down, else it walks */
uint32_t bell_no_rest(CPU *c, uint32_t draw) { return coming(c->r[16]) ? 5u : draw; }

/* the goal just taken (800E16E4 / 800DFB0C, s0 the animal): the door instead */
static void sent(uint32_t a) {
    int i = index_of(a);
    int32_t x, z;
    if (i < 0) return;
    if (!herding(a)) { bell_called(i, a); return; }
    if (!front_of_door(i >= (int)ANIMAL_COUNT, &x, &z)) return;
    if (g_cfg.animalcare) path_to(a, x, z);
    MEM_W32(a + 88, (uint32_t)x);
    MEM_W32(a + 96, (uint32_t)z);
    MEM_W32(a + 52, MEM_R32(a + 52) | MAY_PASS);
    led[i] = TO_FRONT;
    led_since[i] = frame_count();
    best_left[i] = INT32_MAX;
    if (i < (int)ANIMAL_COUNT && (int16_t)MEM_R16(a + 48) == BARN_KIND) {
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
        if (led[i] != CALLED) stuck |= 1u << i;
        led[i] = 0;
        MEM_W32(a + 52, MEM_R32(a + 52) & ~(WALKING_TO | MAY_PASS));
        return near;
    }
    if (led[i] == CALLED) return near;
    /* the animal's frame clears 0x04000000 each time (800E0E38, the sheep's 800DF240); a push sets
     * it again before the step, and so does this (the step asks the doors after it) */
    MEM_W32(a + 52, MEM_R32(a + 52) | MAY_PASS);
    int32_t x, z;
    if (led[i] == TO_FRONT && front_of_door(i >= (int)ANIMAL_COUNT, &x, &z)) {
        int32_t dx = (int32_t)MEM_R32(a + 56) - x, dz = (int32_t)MEM_R32(a + 64) - z;
        if (dx > -FRONT_NEAR && dx < FRONT_NEAR && dz > -FRONT_NEAR && dz < FRONT_NEAR) {
            if (i >= (int)ANIMAL_COUNT) { pass(i, MEM_R16(AREA_KIND) == FARM_KIND ? COOP_KIND : FARM_KIND); return near; }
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

void bell_sent(CPU *c) { sent(c->r[16]); }

/* no other animal in that area stands within SPOT_NEAR of x, z */
static int spot_free(int self, int kind, int32_t x, int32_t z) {
    for (int j = 0; j < WALKERS_N; j++) {
        uint32_t b = record(j);
        if (!MEM_R16(b) || j == self || (int16_t)MEM_R16(b + 48) != kind) continue;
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
    stuck &= ~(1u << i);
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

/* all of them out to the farm, or home, at once (sprites.c): how many went */
int bell_send_all(int out) {
    int n = 0;
    for (int i = 0; i < WALKERS_N; i++) {
        int home = i < (int)ANIMAL_COUNT ? BARN_KIND : COOP_KIND, at = may_go(i);
        if (at == (out ? home : FARM_KIND)) n += pass(i, out ? FARM_KIND : home);
    }
    return n;
}
