/* The cursed tools (bigmine), after Friends of Mineral Town's (the GBA's): sickle, hoe, axe, hammer,
 * watering can and fishing rod, each on its own
 *   cursed   level 6; stuck to the hands (R1, the rucksack, the tool chest and the 3DS's bottom screen and X
 *            button); each use also tires by 10
 *   blessed  level 6, free to put away
 *   mythic   level 7
 * of any of the game's levels. The first five charge and reach as the game's best ones do (its reaches are the
 * GBA's too), then go on to:
 *              level 6                                     level 7
 *   sickle     9 x 9 around the player                     15 x 15
 *   hoe        12 squares ahead, 3 wide                    18 ahead, 5 wide
 *   axe        every stump on the screen                   every stump and branch, for half the stamina
 *   hammer     any boulder in one blow                     every stone and boulder on the screen
 *   can        6 squares ahead, 13 wide                    12 ahead, 21 wide
 *   rod        always a catch, the better ones more often  no junk, more of the large and the rare ones
 * (the guide the player keeps, from Samurai Goroh's tables and others). Digging in a mine, from CURSE_FLOOR
 * down, can turn up a curse for one of the tools carried. To try them (CURSE_TEST) Carter, talked to with no
 * item in hand, and a touch on the tool in hand on the 3DS's bottom screen take the tool in hand from usual to
 * cursed, blessed, mythic and back. It glows at level 6 and flashes at level 7; purple-black cursed, orange blessed,
 * green mythic: in the hands (outfit.c) and on the bottom screen (3ds/ui.c).
 * The cans hold as much as the GBA's too, the usual ones as well (CAN_HOLDS): a unit a square, as the game has it.
 * The option turned off frees the tools at once and stops all of this; what was reached is kept.
 *
 * Saved in the last two of the farm's six bytes nothing uses (80070D2A-2F, see outfit.c: 2A and 2C are the
 * outfits'), so the game's own save carries it and one made without the mod is as it was: two bits a tool, and a
 * mark in 12-15 (A: the first version's, with the hammer's alone in bits 0-1).
 *
 * The game: the tool in hand is 6 bytes at 80071A84 (the id, its level 0-4, how many; a can's water) and the 8
 * carried at 80071A90; ids 1-25 are five levels each of sickle, hoe, axe, hammer and can, 56 and 57 the rods. While
 * Square is held 800C6AFC counts 80071A18 up to 20 a level of the tool (800C6D0C reads the level), then 80128C6C, and
 * at 61 of those the player gives up. So levels 6 and 7 are counted there: 20 each past the fifth, and the giving up
 * waits for them (800C6D7C). A swing's stamina is read at 800C66A0 (s0, negative), its tiredness is a1 at 800C66B0.
 *   Sickle, hoe and can: 800C5098 does one square a tick (JOB_*: the step, how many, what it teaches, the player's
 *   square, the field: 0 the farm, 1 the greenhouse) and answers 1 once done; levels 6 and 7 are done here instead, a
 *   row or a ring a tick. Axe and hammer: 800C523C and 800C541C (800C5300 / 800C54E0: the player's square at
 *   sp + 40 / 42, s0 the field) add the blow, 1 << level, to what the thing in front has had.
 *   Rod: 8011FFA8, and the catch 80120414 walks a table (weights and items) until they pass a roll of 100.
 * 800C8D9C is R1; 800F7D34 moves things in the storage menus (answer 1 done) and 800FB120 in the rucksack's window
 * (answer 0 done). Whatever else takes a cursed tool out of the hands (the blacksmith aside, who keeps it for days) is
 * undone by curse_tick as soon as the player stands free. */
#include "psx.h"
#include "psx_recomp.h"
#include "text_pt.h"
#include "gpu.h"
#include "curse_colours.h"
#include <stdio.h>
#include <string.h>

#define SAVED 0x80070D2Eu
#define MARK 0xB000u
#define OLD_MARK 0xA000u
#define PLAYER 0x80071A00u
#define FACING (PLAYER + 56)        /* 0 row + 1, 1 column - 1, 2 row - 1, 3 column + 1 */
#define HAND 0x80071A84u            /* the tool in hand */
#define BAG 0x80071A90u             /* the tools carried: 8 places of 6 bytes */
#define ITEM_IN_HAND 0x80071A8Au
#define PLAYER_STATE 0x80071A6Cu
#define BUSY 0x6080197Au            /* what keeps the game's control from minding R1 (as NOT_NOW in 3ds/ui.c) */
#define MENU_FLAGS 0x8006C844u
#define MENU_ON 0x18800000u         /* a menu open, opening or closing */
#define MINE 0x8012D110u            /* halfword: the floor, 0 the first of 10 */
#define RANDOM 0x80012A34u          /* (n): 0 .. n - 1 */
#define MENU_PLACE 0x800F82FCu
#define WINDOW_PLACE 0x800FB4B0u
#define PLAY_SOUND 0x8001FABCu
#define CHARGE (PLAYER + 24)        /* halfword: 20 a level */
#define STAMINA (PLAYER + 18)
#define TIREDNESS (PLAYER + 22)
#define CAN_WATER (HAND + 4)
#define ACTION (PLAYER + 60)        /* 22 + 2 a tool: it is being charged */
#define PAST_FULL 0x80128C6Cu       /* word: how long past the fifth level */
#define JOB_STEP 0x80128CB4u
#define JOB_COUNT 0x80128CB8u
#define JOB_TEACHES 0x80128CBCu     /* the tool's use: 40, 150 if it did something */
#define JOB_FIELD 0x80128CC4u
#define JOB_COL 0x80128CC0u
#define JOB_ROW 0x80128CC2u
#define OUT_OF_FIELD 0x800D806Cu    /* (column, row, 0, field): 1 not a square to work */
#define CUT 0x800D876Cu             /* (field, column, row): 1 done */
#define TILL 0x800D8428u
#define WATER 0x800D8320u
#define CHOP 0x800D8C6Cu            /* (field, column, row, the blow; at sp + 16 the tool's level) */
#define SMASH 0x800D88D0u
#define FIELD 0x80071DFCu           /* the farm's 45 x 25 squares and the greenhouse's 7 x 7, 8 bytes each */
#define HOTHOUSE 0x80074124u
#define STONE 58                    /* a stone, 59 and 60 the corner of the boulders of 2 x 2 */
#define BOULDER 60
#define STUMP 61                    /* the same of a stump */
#define BRANCH 62
#define CARTER 10

#define CURSE_FLOOR 4               /* the 5th floor */
#define CURSE_ODDS 25               /* one dig in so many */
#define CURSE_TEST g_cfg.debugmode  /* the touch on the tool in hand changes it at will */
#define STEP 20
#define MOST_LEVEL 4                /* the game's levels of a tool: 0 .. 4 */
#define ALL_POWER 99
#define FOUND_SOUND 19
#define LEVEL_SOUND 19              /* level 6 or 7 reached */
#define SMASH_SOUND 7
#define CURSE_TIRES 10
#define ROD_COSTS 2
#define LARGE_FISH 161
#define MEDIUM_FISH 162
#define SMALL_FISH 163
/* what is on the screen, from the player's square: it is looked at from a corner, so across is column - row and
 * down is column + row (400 wide; more of it above, which is further away) */
#define SCREEN_ACROSS 9
#define SCREEN_UP 13
#define SCREEN_DOWN 9

enum { SICKLE, HOE, AXE, HAMMER, CAN, ROD, TOOLS };

/* stamina by the level charged to */
static const int8_t COST[CAN + 1][7] = {
    { 2, 3, 5, 7, 10, 20, 35 }, { 2, 3, 4, 5, 7, 10, 40 }, { 2, 4, 5, 8, 10, 20, 10 }, { 2, 4, 5, 8, 10, 15, 20 }, { 2, 4, 6, 8, 10, 20, 30 },
};

/* what a can holds, by its level (the GBA's; the game's own: 100, any) */
static const uint8_t CAN_HOLDS[MOST_LEVEL + 1] = { 30, 45, 60, 90, 150 };
#define MODDED_CAN_HOLDS 255

/* 0 .. 5, -1 none of these */
static int tool_of(int id) {
    return id >= 1 && id <= 25 ? (id - 1) / 5 : id == 56 || id == 57 ? ROD : -1;
}

static int state_of(int tool) {
    uint32_t v = MEM_R16(SAVED);
    if (tool < 0) return CURSE_NONE;
    if ((v & 0xF000u) == OLD_MARK) return tool == HAMMER ? (int)(v & 3) : CURSE_NONE;
    return (v & 0xF000u) == MARK ? (int)(v >> tool * 2 & 3) : CURSE_NONE;
}

static void set_state(int tool, int state) {
    uint32_t v = 0;
    for (int t = 0; t < TOOLS; t++) v |= (uint32_t)(t == tool ? state : state_of(t)) << t * 2;
    MEM_W16(SAVED, (uint16_t)(v ? MARK | v : 0));
}

static int in_place(uint32_t place) { return tool_of((int16_t)MEM_R16(place)); }

/* CURSE_NONE, CURSED, BLESSED or MYTHIC, by the tool's id */
int curse_of(int id) { return g_cfg.bigmine ? state_of(tool_of(id)) : CURSE_NONE; }
int curse_state(int tool) { return state_of(tool); }
int curse_tool(int id) { return tool_of(id); }
void curse_set(int tool, int state) { if (tool >= 0 && tool < TOOLS) set_state(tool, state); }
int curse_all_blessed(void) { for (int t = 0; t < TOOLS; t++) if (state_of(t) < BLESSED) return 0; return 1; }
int curse_in_hand(void) { return curse_of((int16_t)MEM_R16(HAND)); }

/* the tool in hand is stuck there */
int curse_holds(void) { return curse_in_hand() == CURSED; }

static uint32_t call_game(CPU *c, uint32_t at, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    uint32_t regs[32], hi = c->hi, lo = c->lo;
    memcpy(regs, c->r, sizeof regs);
    c->r[29] -= 0x80;
    c->r[4] = a0;
    c->r[5] = a1;
    c->r[6] = a2;
    c->r[7] = a3;
    MEM_W32(c->r[29] + 16, a4);
    call_addr(c, at);
    uint32_t v = c->r[2];
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
    return v;
}

static void tell(int what) {
    LOGI("cursed tools: %d", what);
#ifdef __3DS__
    curse_said(what);
#endif
}

/* ------------------------------------------------------------------ stuck to the hands */
static int stuck;                   /* 1 + the tool that was in the hands cursed */

/* each farm tick */
static void paint_pictures(void);
void curse_tick(void) {
    if (g_view2_run) return;
    paint_pictures();
    if (!g_cfg.bigmine) return;
    if (curse_holds()) {
        int tool = in_place(HAND);
        if (stuck != tool + 1) tell(CURSE_STUCK);
        stuck = tool + 1;
        return;
    }
    if (!stuck) return;
    if (state_of(stuck - 1) != CURSED) { stuck = 0; return; }
    if ((MEM_R32(PLAYER_STATE) & BUSY) || (MEM_R32(MENU_FLAGS) & MENU_ON) || MEM_R16(ITEM_IN_HAND)) return;
    for (uint32_t at = BAG; at < BAG + 8 * 6; at += 6) {
        if (in_place(at) != stuck - 1) continue;
        for (uint32_t i = 0; i < 6; i += 2) {   /* back to the hands */
            uint16_t v = (uint16_t)MEM_R16(HAND + i);
            MEM_W16(HAND + i, MEM_R16(at + i));
            MEM_W16(at + i, v);
        }
        return;
    }
}

/* entry of 800C8D9C (R1): 1 = nothing is switched */
int curse_switch(void) {
    if (!curse_holds()) return 0;
    if (!g_view2_run) tell(CURSE_REFUSED);
    return 1;
}

/* entries of 800F7D34 (a0 / a2 the slot and page from, a1 / a3 to) and 800FB120 (a0 / a1): 1 = the move is
 * from or to the hands that hold a cursed tool, refused */
int curse_menu_move(CPU *c) {
    if (!curse_holds() || ((int32_t)c->r[4] && (int32_t)c->r[5])) return 0;       /* slot 0: the hands */
    uint32_t slot = c->r[4] ? c->r[5] : c->r[4], page = c->r[4] ? c->r[7] : c->r[6];
    if (between_call(c, MENU_PLACE, slot, (uint32_t)(int32_t)(int16_t)page) != HAND) return 0;
    if (!g_view2_run) tell(CURSE_REFUSED);
    return 1;
}

int curse_window_move(CPU *c) {
    if (!curse_holds()) return 0;
    if (between_call(c, WINDOW_PLACE, c->r[4], 0) != HAND && between_call(c, WINDOW_PLACE, c->r[5], 0) != HAND) return 0;
    if (!g_view2_run) tell(CURSE_REFUSED);
    return 1;
}

/* ------------------------------------------------------------------ charging */
/* the most the tool in hand charges to (800C6D0C); the tool whose pose it takes (800C7340: a lower level's is
 * over too soon) and the level stones and stumps ask for */
uint32_t curse_charge(uint32_t level) {
    return curse_in_hand() != CURSE_NONE && level < MOST_LEVEL ? MOST_LEVEL : level;
}

uint32_t curse_pose(uint32_t id) {
    return curse_of((int16_t)id) != CURSE_NONE && id <= 25 ? (id - 1) / 5 * 5 + 5 : id;
}

/* the level the swing is charged to, 0 - 6 */
static int charged(void) {
    int state = curse_in_hand(), more = state == CURSE_NONE ? 0 : state == MYTHIC ? 2 : 1;
    int n = (int16_t)MEM_R16(CHARGE) / STEP, past = (int)MEM_R32(PAST_FULL) / STEP;
    if (n < MOST_LEVEL) return n < 0 ? 0 : n;
    return MOST_LEVEL + (past < 0 ? 0 : past > more ? more : past);
}

/* how long past the fifth level, for the giving up at 61 (800C6D7C): the levels past it take their time first */
uint32_t curse_giving_up(uint32_t past) {
    int state = curse_in_hand();
    uint32_t more = state == CURSE_NONE ? 0 : state == MYTHIC ? 2 * STEP : STEP;
    return past > more ? past - more : 0;
}

/* ... each tick there: level 6 or 7 has just been reached */
void curse_charging(CPU *c) {
    int state = curse_in_hand();
    uint32_t past = MEM_R32(PAST_FULL);
    if (state == CURSE_NONE || g_view2_run) return;
    if (past == STEP || (state == MYTHIC && past == 2 * STEP)) between_call(c, PLAY_SOUND, LEVEL_SOUND, 0);
}

/* what a swing costs (800C66A0: negative) and how much it tires (800C66B0, 80120054), for the tool in hand */
uint32_t curse_cost(uint32_t cost) {
    int state = curse_in_hand(), tool = in_place(HAND), level = charged();
    if (state == CURSE_NONE || tool > CAN) return cost;
    int n = COST[tool][level];
    if (state == CURSED) { n = level > MOST_LEVEL ? 100 : n * 5; mine_tool_used(tool); }
    return (uint32_t)-n;
}

/* A can: how much it is filled to (800C58A0, v1 100; 3ds/ui.c). Filling costs 2 there (1 here) and tires as any use
 * of a cursed one */
int curse_can_most(int id) {
    if (!g_cfg.bigmine || tool_of(id) != CAN) return 100;
    return state_of(CAN) != CURSE_NONE ? MODDED_CAN_HOLDS : CAN_HOLDS[(id - 1) % 5];
}

uint32_t curse_filled(uint32_t most) {
    if (!g_cfg.bigmine || in_place(HAND) != CAN) return most;
    int left = (int16_t)MEM_R16(STAMINA) - 1;
    MEM_W16(STAMINA, (uint16_t)(left < 0 ? 0 : left));
    if (curse_holds()) {
        int tired = (int16_t)MEM_R16(TIREDNESS) + CURSE_TIRES;
        MEM_W16(TIREDNESS, (uint16_t)(tired > 100 ? 100 : tired));
    }
    return (uint32_t)curse_can_most((int16_t)MEM_R16(HAND));
}

/* ... what is left once it pours (800C4D44: v1, of a0): levels 6 and 7 take theirs square by square, below */
uint32_t curse_pours(uint32_t had, uint32_t left) {
    return curse_in_hand() != CURSE_NONE && in_place(HAND) == CAN && charged() > MOST_LEVEL ? had : left;
}

uint32_t curse_tires(uint32_t tired) { return curse_holds() ? CURSE_TIRES : tired; }

/* ------------------------------------------------------------------ sickle, hoe and can */
/* entry of 800C5098, each tick of the job: 1 = done here (answer 0, not finished) */
int curse_squares(CPU *c) {
    static const int8_t AHEAD[4][2] = { { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 0 } };
    int tool = in_place(HAND), level = charged();
    if (curse_in_hand() == CURSE_NONE || level <= MOST_LEVEL || (tool != SICKLE && tool != HOE && tool != CAN)) return 0;
    int seven = level > MOST_LEVEL + 1;
    int steps = tool == HOE ? (seven ? 18 : 12) : tool == CAN ? (seven ? 12 : 6) : (seven ? 8 : 5);
    int side = tool == HOE ? (seven ? 2 : 1) : tool == CAN ? (seven ? 10 : 6) : steps - 1;
    int step = (int)MEM_R32(JOB_STEP);
    if (tool == CAN && !MEM_R16(CAN_WATER)) step = steps;       /* it is empty */
    if (step >= steps) {                /* the game's own end */
        MEM_W32(JOB_STEP, MEM_R32(JOB_COUNT) + 1);
        return 0;
    }
    int field = (int16_t)MEM_R16(JOB_FIELD), col = (int16_t)MEM_R16(JOB_COL), row = (int16_t)MEM_R16(JOB_ROW);
    int ax = AHEAD[MEM_R16(FACING) & 3][0], ay = AHEAD[MEM_R16(FACING) & 3][1], did = 0;
    uint32_t regs[32];
    memcpy(regs, c->r, sizeof regs);
    for (int a = tool == SICKLE ? -step : step + 1; a <= (tool == SICKLE ? step : step + 1); a++)
        for (int s = -(tool == SICKLE ? step : side); s <= (tool == SICKLE ? step : side); s++) {
            if (tool == SICKLE && a != -step && a != step && s != -step && s != step) continue;     /* the ring */
            if (tool == CAN) {          /* a unit a square, wet or not, until there is none */
                int water = (int16_t)MEM_R16(CAN_WATER);
                if (water <= 0) break;
                MEM_W16(CAN_WATER, (uint16_t)(water - 1));
            }
            c->r[29] = regs[29] - 0x100;
            c->r[4] = (uint32_t)(col + ax * a - ay * s);
            c->r[5] = (uint32_t)(row + ay * a + ax * s);
            gh_tool_target(c);          /* (the wide greenhouse) */
            uint32_t x = c->r[4], y = c->r[5];
            if (call_game(c, OUT_OF_FIELD, x, y, 0, (uint32_t)field, 0) == 1) continue;
            did |= call_game(c, tool == SICKLE ? CUT : tool == HOE ? TILL : WATER, (uint32_t)field, x, y, 0, 0) == 1;
        }
    memcpy(c->r, regs, sizeof regs);
    if (did) MEM_W32(JOB_TEACHES, 150);
    MEM_W32(JOB_STEP, (uint32_t)step + 1);
    return 1;
}

/* ------------------------------------------------------------------ axe and hammer */
/* the blow on what is in front (800C5364, 800C53C0, 800C5544, 800C55A0: 1 << the level) */
uint32_t curse_power(uint32_t power) {
    return curse_in_hand() != CURSE_NONE && charged() > MOST_LEVEL ? ALL_POWER : power;
}

/* it comes down on a field (800C5300, 800C54E0): all there is on the screen */
void curse_smash(CPU *c) {
    int tool = in_place(HAND), level = charged(), field = (int)c->r[16];
    if (curse_in_hand() == CURSE_NONE || level <= MOST_LEVEL || (tool == HAMMER && level == MOST_LEVEL + 1)) return;
    if (field != 0 && field != 1) return;
    int px = (int16_t)MEM_R16(c->r[29] + 40), py = (int16_t)MEM_R16(c->r[29] + 42), w = field ? 7 : 45, h = field ? 7 : 25, n = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int across = (x - px) - (y - py), down = (x - px) + (y - py);
            if (across < -SCREEN_ACROSS || across > SCREEN_ACROSS || down < -SCREEN_UP || down > SCREEN_DOWN) continue;
            int id = MEM_R16((field ? HOTHOUSE : FIELD) + (uint32_t)(y * w + x) * 8);
            if (tool == HAMMER ? id < STONE || id > BOULDER : id != STUMP && (id != BRANCH || level == MOST_LEVEL + 1)) continue;
            n += call_game(c, tool == HAMMER ? SMASH : CHOP, (uint32_t)field, (uint32_t)x, (uint32_t)y, ALL_POWER, MOST_LEVEL) == 1;
        }
    if (n) between_call(c, PLAY_SOUND, SMASH_SOUND, 0);
}

/* ------------------------------------------------------------------ rod */
static int rod_state(void) { return in_place(HAND) == ROD ? curse_in_hand() : CURSE_NONE; }

uint32_t curse_rod(uint32_t id) { return rod_state() != CURSE_NONE ? 57 : id; }     /* bites as the better one (80120184) */
uint32_t curse_rod_cost(uint32_t cost) { if (rod_state() == CURSED) mine_tool_used(ROD); return rod_state() != CURSE_NONE ? (uint32_t)-ROD_COSTS : cost; }     /* 8012004C */

static int rare(int item) { return item == 103 || item == 234 || (item >= 237 && item <= 242); }   /* the Power Berry, the bottle, the kings */

/* What it brings up, of 100, in place of the water's own odds; to change them, these. The rare ones are those the
 * water, the season and the hour have (none there: a large fish), as often among themselves as the game has them */
static const struct { int8_t junk, small, medium, large, rare; } ODDS[4] = {
    { 0, 0, 0, 0, 0 }, { 10, 10, 25, 40, 15 }, { 10, 10, 25, 40, 15 }, { 0, 10, 20, 50, 20 },
};
static int caught = LARGE_FISH;     /* the one that is not rare */

/* the catch's roll of 100 (80120508, v0; s3 the table's s6 entries, weights and items, the rare ones last) */
uint32_t curse_roll(CPU *c, uint32_t roll) {
    static const int16_t JUNK[4] = { 235, 236, 233, 62 };
    int state = rod_state();
    if (state == CURSE_NONE) return roll;
    int n = (int)between_call(c, RANDOM, 100, 0), all = 0, few = 0;
    caught = LARGE_FISH;
    if (n < ODDS[state].rare) {
        for (uint32_t i = 0; i < c->r[22] && i < 32; i++) {
            int w = (int16_t)MEM_R16(c->r[19] + i * 4);
            all += w;
            if (rare((int16_t)MEM_R16(c->r[19] + i * 4 + 2))) few += w;
        }
        return few > 0 && all <= 100 ? (uint32_t)(all - few) + between_call(c, RANDOM, (uint32_t)few, 0) : 0;
    }
    n -= ODDS[state].rare;
    if (n < ODDS[state].junk) caught = JUNK[between_call(c, RANDOM, 4, 0) & 3];
    else if (n < ODDS[state].junk + ODDS[state].small) caught = SMALL_FISH;
    else if (n < ODDS[state].junk + ODDS[state].small + ODDS[state].medium) caught = MEDIUM_FISH;
    return 0;                           /* the first of the table, never a rare one */
}

/* what is caught (801205E8; 8012081C, nothing) */
uint32_t curse_catch(uint32_t item) {
    return rod_state() != CURSE_NONE && !rare((int16_t)item) ? (uint32_t)caught : item;
}

/* ------------------------------------------------------------------ colours */
/* outfit.c: the state of the tool in hand, + 4 while it shines (level 6 steadily, level 7 flashing) */
int curse_glow(void) {
    int state = curse_in_hand(), tool = in_place(HAND), level = charged();
    if (state == CURSE_NONE || tool < 0 || tool > CAN) return CURSE_NONE;
    if (MEM_R16(ACTION) != 22u + 2u * (uint32_t)tool || level <= MOST_LEVEL) return state;
    return level == MOST_LEVEL + 1 || (MEM_R32(PAST_FULL) / 3 & 1) ? state + 4 : state;
}

/* The tools' own colours and pictures: tool_art.h, which tools/mod_art.py makes from the player's disc; or a
 * tools.dat beside the game, of the same kind (those of curse_colours.h too).
 * By tool, cursed, blessed and mythic: */
typedef struct { uint8_t icon, hand; uint16_t shade[32], pal[16]; uint8_t px[32 * 16]; } Own;     /* painted or not; in
        the hands (224-255 of the body's palettes); the picture, 4 bits a dot, the left one low */
static Own own[TOOLS][3];
/* ... and the farmer's pictures painted dot by dot, all in one block: 14 bytes (Cel), the colours of its own (each
 * its index + 256 if of the tool, and the colour), the dots */
typedef struct { uint16_t picture; uint8_t set, tool, state, bits; uint16_t w, h, colours; } Cel;     /* set: 0 his, 1 the filling's; w in VRAM's halfwords */
static uint16_t *cels;
static uint32_t cels_long;          /* halfwords */

#include "tool_art.h"
static int take_art(const uint8_t *b, uint32_t size) {
    uint32_t n, at = 4 + sizeof own, i = 0;
    if (size < at + 4 || memcmp(b, "HMT2", 4)) return 0;
    memcpy(&n, b + at, 4);
    at += 4;
    free(cels);
    cels_long = 0;
    if (!(cels = malloc(size - at + 2))) return 0;
    memcpy(own, b + 4, sizeof own);
    memcpy(cels, b + at, size - at);
    uint32_t most = (size - at) / 2;
    for (uint32_t k = 0; k < n; k++) {              /* whole? */
        const Cel *c = (const Cel *)(cels + i);
        if (i + sizeof(Cel) / 2 > most || (i += sizeof(Cel) / 2 + c->colours * 2u + (uint32_t)c->w * c->h) > most) return 1;
    }
    cels_long = n ? most : 0;
    return 1;
}
static const Own *painted(int tool, int state) {
    static int read;
    if (!read) {
        char path[1100];
        read = 1;
        take_art((const uint8_t *)TOOL_ART, sizeof TOOL_ART);
        snprintf(path, sizeof path, "%stools.dat", exe_dir_path());
        FILE *f = fopen(path, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            long size = ftell(f);
            uint8_t *b = size > 0 && size < 4 << 20 ? malloc((size_t)size) : NULL;
            fseek(f, 0, SEEK_SET);
            int good = b && fread(b, 1, (size_t)size, f) == (size_t)size && take_art(b, (uint32_t)size);
            LOGI("cursed tools: %s %s", path, good ? "read" : "is not right");
            free(b);
            fclose(f);
        }
    }
    return tool < 0 || state < CURSED || state > MYTHIC ? NULL : &own[tool][state - 1];
}

static uint32_t shine(uint32_t v, int state) {     /* half way to the light's */
    const uint8_t *to = SHINES[state - 1];
    return ((v & 31) + to[0]) / 2 | ((v >> 5 & 31) + to[1]) / 2 << 5 | ((v >> 10 & 31) + to[2]) / 2 << 10;
}

static int light(uint32_t c) { return (int)((c & 31) * 5 + (c >> 5 & 31) * 9 + (c >> 10 & 31) * 2); }

/* a colour of the tool in hand: which of its 32, as curse_glow says */
uint32_t curse_shade(uint32_t c, int glow, int which) {
    int state = glow & 3;
    const Own *o = painted(in_place(HAND), state);
    if (!o || !c) return c;             /* (the black of the iron's is a colour too: 8000) */
    uint32_t v = (o->hand ? o->shade : SHADE[state - 1])[which & 31];
    if (glow & 4) v = shine(v, state);
    return v | (c & 0x8000);
}

/* a picture of the player's own: its dots, or NULL; put in pal what it brings, shining if so */
const uint16_t *curse_cel(int set, int picture, int glow, uint16_t *pal, int *w, int *h) {
    int tool = in_place(HAND), state = glow & 3;
    painted(tool, state);
    for (uint32_t i = 0; i < cels_long;) {
        const Cel *c = (const Cel *)(cels + i);
        const uint16_t *more = cels + i + sizeof(Cel) / 2, *dots = more + c->colours * 2;
        i += sizeof(Cel) / 2 + c->colours * 2u + (uint32_t)c->w * c->h;
        if (c->picture != picture || c->set != set || c->tool != tool || c->state != state) continue;
        if (c->bits == 4) memset(pal, 0, 32);
        for (int k = 0; k < c->colours; k++) {
            uint32_t v = more[k * 2 + 1];
            if ((glow & 4) && more[k * 2] >> 8) v = shine(v, state);
            pal[more[k * 2] & (c->bits == 4 ? 15 : 255)] = (uint16_t)(v | 0x8000);
        }
        *w = c->w;
        *h = c->h;
        return dots;
    }
    return NULL;
}

/* the 16 colours of a swing's trail or of the can being filled, dark to light */
void curse_thin(uint16_t *pal, int state, int trail) {
    uint16_t was[16];
    int n = 0;
    memcpy(was, pal, sizeof was);
    for (int k = 0; k < 16; k++) n += (was[k] & 0x7FFF) != 0;
    for (int k = 0; k < 16; k++) {
        int before = 0;
        if (!(was[k] & 0x7FFF)) continue;
        for (int j = 0; j < 16; j++)
            before += (was[j] & 0x7FFF) && (light(was[j]) < light(was[k]) || (light(was[j]) == light(was[k]) && j < k));
        pal[k] = (uint16_t)(THIN[trail][(state & 3) - 1][n > 1 ? 15 * before / (n - 1) : 0] | (was[k] & 0x8000));
    }
}

/* The pictures of the tools carried, held up when they are switched (800D7144) and on the 3DS's bottom screen: the
 * game loads up to 18 (800D6A94: their ids at 800A0494, then 30 bytes each: +0 / +2 the place, +8 / +10 the size, +24
 * / +26 the palette of 16), and each tool's is the same for its five levels but for the palette. They are painted over
 * there, and back; the rods' dots too, whose float has the same colours. */
#define PICTURES 0x800A0494u
#define SHOWN 18
static struct { int16_t id; uint8_t state, own; uint16_t game[16], ours[16], px[32 * 8], now[32 * 8]; } shown[SHOWN];
static int look;                    /* ticks to look at them all the same */

static void send(int x, int y, int w, int h, const uint16_t *v) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)y << 16 | (uint32_t)x);
    gpu_write_gp0((uint32_t)h << 16 | (uint32_t)w);
    for (int i = 0; i < w * h; i += 2) gpu_write_gp0(v[i] | (uint32_t)v[i + 1] << 16);
}

static const uint16_t *vram_at(int x, int y, int w, int h) {
#ifdef __3DS__
    return gpu_vram_rect(x, y, w, h) + y * 1024 + x;
#else
    (void)w, (void)h;
    return gpu_vram() + y * 1024 + x;
#endif
}

void curse_pictures_loaded(void) { look = 12; }     /* entry of 800D6A94 */

static int dot(const uint16_t *px, int k) { return px[k / 4] >> (k & 3) * 4 & 15; }

/* a rod: in each row its left dot light, the right one dark; the float (down on the right) as it is */
/* (PLAIN: the rods as they are in the game, only the float is changed: their browns in five) */
#define PLAIN 4
static void paint_rod(int i, int state) {
#define FLOAT(k) ((k) % 32 >= 17 && (k) / 32 >= 19)
    static const uint16_t red[10] = { 0x042F, 0x0874, 0x319F, 0x39FC, 0x365B, 0x639F, 0x433F, 0x4FFF, 0x2E97, 0x3F3C };         /* the float: red and yellow */
    static const char *const rows[7] = { ".aba.", "abcba", "addba", "effge", ".ghg.", ".iji.", "..i.." };
    const uint16_t *pal = shown[i].game;
    int is[16] = { 0 }, n = 0, none = -1;
    for (int k = 0; k < 16; k++) if (pal[k] & 0x7FFF) is[n++] = k; else none = k;
    memcpy(shown[i].ours, pal, sizeof shown[i].ours);
    memcpy(shown[i].now, shown[i].px, sizeof shown[i].now);
    int own = state == PLAIN ? 5 : 3, five[16] = { 0 };
    if (n < own + 10 || none < 0) return;
    if (own == 5) {                                     /* each colour of the rod to one of five, from dark to light */
        int l[16], in[16], m = 0;
        uint32_t used = 0;
        for (int k = 0; k < 32 * 32; k++) if (!FLOAT(k)) used |= 1u << dot(shown[i].px, k);
        for (int k = 0; k < 16; k++) {
            l[k] = (pal[k] & 31) * 3 + (pal[k] >> 5 & 31) * 6 + (pal[k] >> 10 & 31);
            if (!(used >> k & 1) || !(pal[k] & 0x7FFF)) continue;
            int j = m++;
            for (; j > 0 && l[in[j - 1]] > l[k]; j--) in[j] = in[j - 1];
            in[j] = k;
        }
        for (int j = 0; j < m; j++) five[in[j]] = j * 5 / m;
        for (int g = 0; g < 5; g++) for (int j = m - 1; j >= 0; j--) if (five[in[j]] == g) { shown[i].ours[is[g]] = pal[in[j - (j > 0 && five[in[j - 1]] == g)]]; break; }
    }
#define DOT(k, to) (shown[i].now[(k) / 4] = (uint16_t)((shown[i].now[(k) / 4] & ~(15 << ((k) & 3) * 4)) | (to) << ((k) & 3) * 4))
    for (int y = 0; y < 32; y++) {
        int first = -1, last = -1;
        for (int k = y * 32; k < y * 32 + 32; k++) {
            if (FLOAT(k)) DOT(k, none);
            else if (pal[dot(shown[i].px, k)] & 0x7FFF) { if (first < 0) first = k; last = k; }
        }
        for (int k = y * 32; k < y * 32 + 32; k++)
            if (!FLOAT(k) && pal[dot(shown[i].px, k)] & 0x7FFF) DOT(k, is[own == 5 ? five[dot(shown[i].px, k)] : k == first ? 2 : k == last ? 0 : 1]);
    }
    for (int k = 0; k < 35; k++) if (rows[k / 5][k % 5] != '.') DOT((21 + k / 5) * 32 + 21 + k % 5, is[own + rows[k / 5][k % 5] - 'a']);
    for (int k = 0; k < 3 && own == 3; k++) shown[i].ours[is[k]] = RODS[state - 1][k] | 0x8000;
    for (int k = 0; k < 10; k++) shown[i].ours[is[own + k]] = red[k] | 0x8000;
}

/* outfit.c: the state of the rod in hand, and its colours */
int curse_rod_colours(uint16_t *three) {
    int state = g_cfg.bigmine ? rod_state() : CURSE_NONE;
    if (state != CURSE_NONE) memcpy(three, RODS[state - 1], 6);
    return state;
}

static void paint_pictures(void) {
    static uint32_t was, ticks;
    uint32_t now = MEM_R16(SAVED) | (uint32_t)!!g_cfg.bigmine << 16;
    if (now != was) look = 2;
    was = now;
    if (look) look--;
    else if (++ticks & 15) return;
    for (uint32_t i = 0; i < SHOWN; i++) {
        int id = (int16_t)MEM_R16(PICTURES + i * 2), tool = tool_of(id), state = curse_of(id);
        if (tool < 0) { shown[i].id = 0; continue; }
        uint32_t r = PICTURES + 2 * SHOWN + i * 30;
        int cx = (int16_t)MEM_R16(r + 24), cy = (int16_t)MEM_R16(r + 26);
        int x = (cx < 1008 ? 832 : 960) + (int16_t)MEM_R16(r), y = (int16_t)MEM_R16(r + 2);
        if (MEM_R16(r + 8) != 32 || MEM_R16(r + 10) != 32 || cx < 0 || cx > 1008 || cy < 0 || cy > 511 || x < 832 || x > 1016 || y < 0 || y > 224) continue;
        uint16_t pal[16];
        memcpy(pal, vram_at(cx, cy, 16, 1), sizeof pal);
        if (shown[i].id != id || memcmp(pal, shown[i].state ? shown[i].ours : shown[i].game, sizeof pal)) {     /* the game's */
            int some = 0;
            for (int k = 0; k < 16; k++) some |= pal[k];
            shown[i].id = 0;
            if (!some) continue;
            shown[i].id = (int16_t)id;
            shown[i].state = shown[i].own = 0;
            memcpy(shown[i].game, pal, sizeof pal);
            const uint16_t *v = vram_at(x, y, 8, 32);
            for (int k = 0; k < 32; k++) memcpy(shown[i].px + k * 8, v + k * 1024, 16);
        }
        if (tool == ROD && !state && g_cfg.bigmine) state = PLAIN;
        if (shown[i].state == state) continue;
        const Own *o = state == PLAIN ? NULL : painted(tool, state);
        int mine = state && (tool == ROD || (o && o->icon));        /* its dots too */
        if (!state) ;
        else if (o && o->icon) {
            memcpy(shown[i].ours, o->pal, sizeof shown[i].ours);
            memcpy(shown[i].now, o->px, sizeof shown[i].now);
        } else if (tool == ROD) paint_rod((int)i, state);
        else for (int k = 0; k < 16; k++) shown[i].ours[k] = (uint16_t)(PICTURE[tool][state - 1][k] | (shown[i].game[k] & 0x8000));
        send(cx, cy, 16, 1, state ? shown[i].ours : shown[i].game);
        if (mine || shown[i].own) send(x, y, 8, 32, mine ? shown[i].now : shown[i].px);
        shown[i].state = (uint8_t)state;
        shown[i].own = (uint8_t)mine;
    }
}

/* the tool's picture as it is now, 32 x 32 (3ds/ui.c): 1 = given */
int curse_icon(int id, uint16_t *out) {
    for (int i = 0; i < SHOWN; i++) {
        if (!id || shown[i].id != id) continue;
        const uint16_t *pal = shown[i].state ? shown[i].ours : shown[i].game;
        for (int k = 0; k < 32 * 32; k++) out[k] = pal[dot(shown[i].own ? shown[i].now : shown[i].px, k)];
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ where they come from */
/* a square of the mine is dug and about to give its item (801135DC) */
void curse_dig(CPU *c) {
    if (g_view2_run || !g_cfg.bigmine || (int16_t)MEM_R16(MINE) < CURSE_FLOOR) return;
    int can[9], n = 0;
    for (int i = 0; i < 9; i++) {
        int tool = in_place(i ? BAG + (uint32_t)(i - 1) * 6 : HAND);
        if (tool >= 0 && state_of(tool) == CURSE_NONE) can[n++] = tool;
    }
    if (!n || between_call(c, RANDOM, CURSE_ODDS, 0) != 0) return;
    set_state(can[between_call(c, RANDOM, (uint32_t)n, 0) % (uint32_t)n], CURSED);
    between_call(c, PLAY_SOUND, FOUND_SOUND, 0);
    tell(CURSE_FOUND);
}

/* the lake's floors have one each (mine.c): the player's own becomes it. All the tools at their best first, as in the
 * GBA's, unless any will do */
int curse_find(int tool, int any) {
    int best = 0, there = 0;
    if (!g_cfg.bigmine || state_of(tool) != CURSE_NONE) return 0;
    for (uint32_t i = 0; i < 9 + 64; i++) {
        int id = (int16_t)MEM_R16(!i ? HAND : i < 9 ? BAG + (i - 1) * 6 : 0x80070EC2u + (i - 9) * 6), t = tool_of(id);
        if (t < 0) continue;
        if (t == ROD ? id == 57 : id % 5 == 0) best |= 1 << t;      /* (the fishing pole Greg gives, not the rod) */
        if (t == tool && i < 9) there = 1;
    }
    if (!there || (!any && best != (1 << TOOLS) - 1)) return 0;
    set_state(tool, CURSED);
    between_call(&g_cpu, PLAY_SOUND, FOUND_SOUND, 0);
    tell(CURSE_FOUND);
    return 1;
}

/* to try them: the tool in hand is the next thing (3ds/ui.c, a touch on it) */
void curse_try_next(void) {
    int tool = in_place(HAND);
    if (!CURSE_TEST || !g_cfg.bigmine || tool < 0) return;
    set_state(tool, (state_of(tool) + 1) & 3);
    if (state_of(tool) == CURSED) stuck = tool + 1;
    tell(CURSE_NOW + state_of(tool));
}

/* Carter (as Anna's outfits: outfit_talk_start, at the same places): a villager is talked to with no item in
 * hand; the first text of the talk is written over once loaded */
static int carter;                  /* 1 + the state his words are about, 0 none */

void curse_talk_start(uint32_t villager, uint32_t player) {
    if (g_view2_run || !g_cfg.bigmine) return;
    carter = 0;
    if (MEM_R16(villager) != CARTER || MEM_R16(player + 0x8A) || in_place(HAND) < 0) return;
    if (curse_holds()) carter = 1 + CURSED;
}

void curse_text_loaded(void) {
    static const char *const en[] = {
        "(Test) A dark power goes\ninto your tool...\nIt is cursed!",
        "I can feel a dark curse on\nthat tool. Let us pray...\nThere! It is blessed now.",
        "What a blessed tool!\nThe Goddess gives it all of\nher strength. It is mythic!",
        "(Test) The power leaves\nyour tool. It is as it\nused to be." };
    static const char *const pt[] = {
        "(Teste) Um poder sombrio\nentra na ferramenta...\nEla está amaldiçoada!",
        "Sinto uma maldição nessa\nferramenta. Vamos rezar...\nPronto! Está abençoada.",
        "Que ferramenta abençoada!\nA Deusa lhe dá toda a sua\nforça. Agora é mítica!",
        "(Teste) O poder deixa a\nferramenta. Ela voltou a\nser como era." };
    if (g_view2_run || !carter) return;
    if (g_cfg.bigmine) {                            /* as in the GBA's (mine.c) */
        carter = 0;
        talk_put(talk_put_words(5, mine_carter(in_place(HAND))), 0xFFFF);
        return;
    }
    talk_put(talk_put_words(5, (GAME_PT ? pt : en)[carter - 1]), 0xFFFF);
    set_state(in_place(HAND), carter & 3);
    carter = 0;
}
