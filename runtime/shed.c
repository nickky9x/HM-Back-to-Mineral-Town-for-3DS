/* The wood shed keeps stone too (stoneshed). The button at its door opens it as the shipping bin (shipbin.c): a place of lumber,
 * a place of stone, up to 999 of each; the lumber is the game's own count. A stone broken on the farm gives 1, a big one or
 * a rock 6. A stone stuck into the ground is a post of a fence that does not rot (sprinkler.c puts it down and draws it): a hurricane's
 * or a blizzard's night breaks one in 32, and the hammer clears what is left. Gotz's buildings take less lumber and stone. */
#include "psx.h"
#include "psx_recomp.h"
#include <stdio.h>
#include <string.h>

#define POST ((int)NEW_ITEM + ITEM_STONE_POST)
#define BROKEN ((int)NEW_ITEM + ITEM_BROKEN_POST)
#define FIELD 0x80071DFCu
#define CELLS (45u * 25u)
#define LUMBER 0x80070D38u
#define PLAYER 0x80071A00u
#define HAND 0x8Au
#define FIELD_AT 0x800DAF60u
#define HAMMER 0x800D88D0u
#define RANDOM 0x80012A34u
#define SOUND 0x8001FABCu
#define PRICES 0x80128278u               /* money, lumber: five buildings, a halfword each */
#define MOST 999
#define WEATHER 0x8007AD00u

/* lumber and stone: the hen house, the house, the barn, the bigger house, the greenhouse, the sturdy one, the bigger, the wide */
static const uint16_t TAKES[8][2] = { { 320, 100 }, { 280, 90 }, { 370, 130 }, { 560, 190 }, { 420, 160 }, { 450, 250 }, { 380, 120 }, { 680, 220 } };
static const uint16_t WAS[5] = { 420, 370, 500, 750, 580 };
static int on(void) { return g_cfg.stoneshed && !g_view2_run; }

void shed_add(int n) {
    int v = MEM_R16(KEPT_STONE) + n;
    MEM_W16(KEPT_STONE, (uint16_t)(v > MOST ? MOST : v < 0 ? 0 : v));
}

/* entry of 800C84DC (a0 the player): 1 done here; lumber held goes in as the game does it */
int shed_open(CPU *c) {
    uint32_t p = c->r[4];
    int id = (int16_t)MEM_R16(p + HAND);
    if (!on() || p != PLAYER) return 0;
    if (id == POST) {
        MEM_W32(PLAYER + 0x6C, MEM_R32(PLAYER + 0x6C) & 0xE7FF7FFFu);
        between_call(c, 0x800D666Cu, (uint32_t)POST, 0);
        between_call(c, 0x800D7328u, PLAYER + HAND, 0);
        between_call(c, 0x800CB4E0u, 0, 0);
        shed_add(1);
        between_call(c, SOUND, 7, 0);
        return 1;
    }
    if (id) return 0;
    shed_menu_open(c);
    return 1;
}

/* entry of 800D88D0 (field, column, row, ...): the hammer. 1 done here */
int shed_hammer(CPU *c) {
    static int inside;
    uint32_t a[4] = { c->r[4], c->r[5], c->r[6], c->r[7] }, sp = c->r[29], ra = c->r[31];
    if (!on() || inside) return 0;
    uint32_t regs[32];
    memcpy(regs, c->r, sizeof regs);
    c->r[29] = sp - 0x40;
    c->r[7] = 0;
    call_addr(c, FIELD_AT);
    uint32_t at = c->r[2];
    memcpy(c->r, regs, sizeof regs);
    int id = at ? (int16_t)MEM_R16(at) : 0;
    int gives = id == 58 ? 1 : id == 59 || id == 60 || (id >= 364 && id <= 369) ? 6 : 0;
    if (!gives && id != BROKEN) return 0;
    if (id == BROKEN) MEM_W16(at, 58);              /* (as a stone: it crumbles; the game's broken fence showed its wood) */
    inside = 1;
    c->r[4] = a[0]; c->r[5] = a[1]; c->r[6] = a[2]; c->r[7] = a[3];
    call_addr(c, HAMMER);
    inside = 0;
    c->r[31] = ra;
    int now = (int16_t)MEM_R16(at);
    if (id == BROKEN) { if (now == 58) MEM_W16(at, (uint16_t)BROKEN); }
    else if (now != id && a[0] == 0) shed_add(gives);
    return 1;
}

/* entry of 800F474C (a0 a thing of an area's list, off the farm; v0 1: it broke): as on the farm. 1 done here */
#define SMASH_OUTSIDE 0x800F474Cu
int shed_hammer_outside(CPU *c) {
    static int inside;
    if (!on() || inside) return 0;
    uint32_t ra = c->r[31], sp = c->r[29];
    int id = (int16_t)MEM_R16(c->r[4] + 2), gives = id == 58 ? 1 : id == 59 || id == 60 || (id >= 364 && id <= 369) ? 6 : 0;
    inside = 1;
    call_addr(c, SMASH_OUTSIDE);
    inside = 0;
    c->r[29] = sp;
    c->r[31] = ra;
    if (c->r[2] == 1) shed_add(gives);
    return 1;
}

/* entry of 800DA454 (a0 a square, a1 one in so many): the storm's rounds (back at 800D90CC) ask it of every square */
static void breaks(uint32_t at, int sure) {
    if ((int16_t)MEM_R16(at) == POST && (sure || !(between_call(&g_cpu, RANDOM, 32, 0) % 32))) MEM_W16(at, (uint16_t)BROKEN);
}
void shed_rot(CPU *c) { if (!g_view2_run && c->r[31] == 0x800D90CCu) breaks(c->r[4], 0); }

/* ------------------------------------------------------------------ the buildings */
int shed_stone(int work) { return TAKES[work & 7][1]; }
int shed_wood(int work) { return TAKES[work & 7][0]; }
/* each tick: the game's table */
void shed_prices(void) {
    if (g_view2_run) return;
    for (uint32_t b = 0; b < 5; b++) {
        uint32_t at = PRICES + b * 4 + 2;
        uint32_t k = b;
        __asm__("" : "+r"(k), "+r"(at));            /* (else gcc joins the address with the tables': a .3dsx can't hold the sum) */
        int v = MEM_R16(at), was = on() ? WAS[k] : TAKES[k][0], now = on() ? TAKES[k][0] : WAS[k];
        if (v == was && v != now) MEM_W16(at, (uint16_t)now);
    }
}
static int offered(void) {
    int w = build_work_offered(), b = (int)MEM_R32(0x8012D7D4u);
    return w ? w : b < 0 || b > 4 ? 4 : b;
}
/* 80118588: the lumber he has, asked against what it takes; without the stone it is none */
uint32_t shed_enough(uint32_t lumber) {
    if (!on() || MEM_R16(KEPT_STONE) >= shed_stone(offered())) return lumber;
    char t[64];
    snprintf(t, sizeof t, "It takes %d stone too: you have %d.", shed_stone(offered()), MEM_R16(KEPT_STONE));
    mine_says(t);
    return 0;
}
/* 801185E4: paid */
void shed_paid(uint32_t work) { (void)work; if (on()) shed_add(-shed_stone(offered())); }

/* ------------------------------------------------------------------ the rocks off the farm */
/* What lies about in each area is a list (24 bytes a thing: the kind of area, the item, flags, the place from +8), its place at
 * 8007A5C4 + n * 4 and how many things at 8007A610 + n * 2. The disc has nine stumps and one rock; Friends of Mineral
 * Town's rocks are by the mine and the hot spring: the two areas' lists go on, longer, where there is room for them */
#define LISTS 0x8007A5C4u
#define MANY 0x8007A610u
#define ROCK 59
typedef struct { uint32_t n, was, from, to; int many, more; int16_t at[3][3]; } Rocks;
static const Rocks ROCKS[2] = {
    { 13, 9, 0x8004FAFCu, 0x80105694u, 13, 3, { { -12680, -1752, 6000 }, { -3500, -2090, 6300 }, { -5200, -2036, 7450 } } },     /* the lake, by the mine (the farm module's instructions of 80104EC8) */
    { 12, 11, 0x8004F9F4u, 0x8001CA80u, 12, 3, { { -6700, -1892, 3500 }, { -5300, -1892, 6200 }, { -9300, -1892, 3500 } } } };     /* the hot spring */
void shed_rocks(void) {
    if (g_view2_run) return;
    for (int i = 0; i < 2; i++) {
        const Rocks *r = &ROCKS[i];
        uint32_t ptr = LISTS + r->n * 4, n = r->was + (uint32_t)r->more, last = r->to + (n - 1) * 24, now = MEM_R32(ptr);
        int there = now == r->to && (int16_t)MEM_R16(last) == r->many && (int16_t)MEM_R16(last + 2) == ROCK && (int32_t)MEM_R32(last + 8) == r->at[r->more - 1][0];
        if (!on()) { if (now == r->to) { if (there) for (uint32_t k = 0; k < r->was * 24; k += 4) MEM_W32(r->from + k, MEM_R32(r->to + k)); MEM_W32(ptr, r->from); MEM_W16(MANY + r->n * 2, (uint16_t)r->was); } continue; }
        if (there || (now != r->from && now != r->to)) continue;
        for (uint32_t k = 0; k < r->was * 24; k += 4) MEM_W32(r->to + k, MEM_R32(r->from + k));
        for (int j = 0; j < r->more; j++) {
            uint32_t at = r->to + (r->was + (uint32_t)j) * 24;
            MEM_W16(at, (uint16_t)r->many); MEM_W16(at + 2, ROCK); MEM_W16(at + 4, 1087); MEM_W16(at + 6, 0);
            for (uint32_t k = 0; k < 3; k++) MEM_W32(at + 8 + k * 4, (uint32_t)(int32_t)r->at[j][k]);
            MEM_W32(at + 20, 0);
        }
        MEM_W32(ptr, r->to);
        MEM_W16(MANY + r->n * 2, (uint16_t)n);
    }
}

void shed_debug(int what) {
    if (what == DEBUG_SHED) { MEM_W16(LUMBER, MOST); MEM_W16(KEPT_STONE, MOST); mine_says("Debug: 999 lumber, 999 stone."); return; }
    if (what == DEBUG_STORM) { for (uint32_t i = 0; i < CELLS; i++) breaks(FIELD + i * 8, i % 2); mine_says("Debug: every other post is broken."); return; }
    int32_t x = (int32_t)MEM_R32(PLAYER + 256), z = (int32_t)MEM_R32(PLAYER + 264);
    int col = (x + 4200) / 400, row = (1400 - z) / 400, n = 0;
    static const uint16_t WHAT[6] = { 58, 58, 62, 64, 58, 64 };
    for (int k = 0; k < 12; k++) {
        int c = col - 2 + k % 6, r = row + 2 + k / 6;
        if (c < 0 || r < 0 || c >= 45 || r >= 25) continue;
        uint32_t at = FIELD + (uint32_t)(r * 45 + c) * 8;
        MEM_W16(at, k < 6 ? WHAT[k] : (uint16_t)POST); MEM_W16(at + 2, 360); MEM_W32(at + 4, 0);
        n++;
    }
    mine_says(n ? "Debug: stones, weeds, a branch and stone posts below you." : "Debug: stand on the farm's field.");
}
