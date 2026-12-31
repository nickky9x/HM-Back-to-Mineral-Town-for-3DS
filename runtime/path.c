/* The shortest way for the animals the bell calls (animalcare, bell.c): the ground round the goal in squares of half
 * a field, flooded from the goal outwards; each animal steps to the next square nearer to it.
 *
 * Whether one may stand on a square is asked as its walk does (800D12B8 calls 800BE208: the point, the area in the
 * high half of a1, the half sizes from its entry in the item table, and on the stack two places for the answer, who
 * asks and a mask: 0x8031, less the player's 0x1 here): PER_FRAME squares a frame, each asked once, so a ring costs
 * little; one the flood has not reached yet (or cannot) walks straight for the goal meanwhile (sprites.c). Two
 * floods: the chickens are smaller and pass over the things on the ground. */
#include "psx.h"
#include "psx_recomp.h"
#include <string.h>

#define AREA_KIND 0x800A0466u
#define ITEM_TABLE 0x8006C858u
#define STANDS 0x800BE208u
#define ASKED 0x80128810u                /* how many asked this frame: 50 at most, then all is free */
#define WALK_TOGGLE 0x80128D58u
#define HEN 265
#define COW 353
#define W 150
#define H 100
#define LEFT 45                          /* the squares left of the field's edge and above it */
#define TOP 30
#define EDGE_X (-4400)
#define EDGE_Z 1600
#define FIELD 399                        /* a field; a square is half of it, every other middle a field's */
#define PER_FRAME 40
#define FAR 0xFFFFu
#define WALL 0xFFFEu

typedef struct {
    int on, area, start, end;            /* the squares still to look round: the queue's */
    int32_t gx, gz;
    uint32_t half_x, half_z, mask;
    uint16_t steps[W * H], queue[W * H];
} Flood;
static Flood floods[2];

static int32_t mid_x(int i) { return EDGE_X + (i - LEFT) * FIELD / 2; }
static int32_t mid_z(int j) { return EDGE_Z - (j - TOP) * FIELD / 2; }
static int nearest(int32_t v) { return (int)((v * 2 + FIELD / 2 + FIELD * 1000) / FIELD) - 1000; }
static int square(int32_t x, int32_t z) {
    int i = nearest(x - EDGE_X) + LEFT, j = nearest(EDGE_Z - z) + TOP;
    return i < 1 || j < 1 || i >= W - 1 || j >= H - 1 ? -1 : j * W + i;
}

static int stands(CPU *c, const Flood *f, int at) {
    uint32_t regs[32], hi = c->hi, lo = c->lo, scale = g_cycle_scale, asked = MEM_R32(ASKED);
    memcpy(regs, c->r, sizeof regs);
    uint32_t sp = regs[29] - 0x100u, p = sp + 0x40u;
    MEM_W32(p, (uint32_t)mid_x(at % W));
    MEM_W32(p + 4, MEM_R32(0x80071B04u));
    MEM_W32(p + 8, (uint32_t)mid_z(at / W));
    MEM_W32(p + 12, 0);
    MEM_W32(sp + 16, p + 16);
    MEM_W32(sp + 20, p + 20);
    MEM_W32(sp + 24, 0);
    MEM_W32(sp + 28, f->mask);
    MEM_W32(ASKED, 0);
    c->r[29] = sp;
    c->r[4] = p;
    c->r[5] = (uint32_t)f->area << 16;
    c->r[6] = f->half_x;
    c->r[7] = f->half_z;
    g_cycle_scale = 0;                   /* no time of the game's */
    call_addr(c, STANDS);
    int no = c->r[2] != 0;
    g_cycle_scale = scale;
    MEM_W32(ASKED, asked);
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
    return !no;
}

void path_to(uint32_t rec, int32_t x, int32_t z) {
    int hen = MEM_R16(rec) == HEN;
    Flood *f = &floods[hen];
    int area = MEM_R16(AREA_KIND);
    if (f->on && f->area == area && f->gx == x && f->gz == z) return;
    f->on = 0;
    int at = square(x, z);
    if (at < 0) return;
    uint32_t e = MEM_R32(ITEM_TABLE) + (uint32_t)(hen ? HEN : COW) * 40u;
    f->half_x = MEM_R16(e + 36);
    f->half_z = MEM_R16(e + 38);
    f->mask = hen ? 0x30u : 0x8030u;
    f->area = area;
    f->gx = x;
    f->gz = z;
    memset(f->steps, 0xFF, sizeof f->steps);
    f->steps[at] = 0;
    f->queue[0] = (uint16_t)at;
    f->start = 0;
    f->end = 1;
    f->on = 1;
}

/* the farm's frame */
void path_tick(CPU *c) {
    if (g_view2_run) return;
    static const int side[4] = { W, -1, -W, 1 };         /* the ways: 0 z down, 1 x down, 2 z up, 3 x up */
    int left = PER_FRAME;
    for (int k = 0; k < 2; k++) {
        Flood *f = &floods[k];
        if (!f->on) continue;
        if (f->area != MEM_R16(AREA_KIND)) { f->on = 0; continue; }
        while (left > 0 && f->start < f->end) {
            int at = f->queue[f->start++], i = at % W, j = at / W;
            for (int d = 0; d < 4; d++) {
                if ((d == 0 && j == H - 1) || (d == 1 && i == 0) || (d == 2 && j == 0) || (d == 3 && i == W - 1)) continue;
                int to = at + side[d];
                if (f->steps[to] != FAR) continue;
                left--;
                if (!stands(c, f, to)) { f->steps[to] = WALL; continue; }
                f->steps[to] = (uint16_t)(f->steps[at] + 1);
                f->queue[f->end++] = (uint16_t)to;
            }
        }
    }
}

/* the way for one who walks at that speed, and in *calls for how many steps (at most every); -1: not known */
int path_way(uint32_t rec, int32_t speed, int32_t every, int32_t *calls) {
    static const int side[4] = { W, -1, -W, 1 };
    Flood *f = &floods[MEM_R16(rec) == HEN];
    if (!f->on || f->area != (int16_t)MEM_R16(rec + 48) || f->gx != (int32_t)MEM_R32(rec + 88) || f->gz != (int32_t)MEM_R32(rec + 96)) return -1;
    int32_t x = (int32_t)MEM_R32(rec + 56), z = (int32_t)MEM_R32(rec + 64);
    int at = square(x, z), now = MEM_R16(rec + 34) & 3, way = -1;
    if (at < 0) return -1;
    int32_t dx = mid_x(at % W) - x, dz = mid_z(at / W) - z;
    uint16_t here = f->steps[at];
    if (here == 0) return -1;
    if (here >= WALL) {                                   /* squeezed at something's edge: to the square beside, the nearest to the goal */
        for (int d = 0; d < 4; d++) if (f->steps[at + side[d]] < here) { here = f->steps[at + side[d]]; way = d; }
        if (here >= WALL) return -1;
        int32_t a = way & 1 ? (dx < 0 ? -dx : dx) : (dz < 0 ? -dz : dz);
        *calls = (FIELD / 2 + a) / speed;
    } else {
        for (int d = 0; d < 4; d++) if (f->steps[at + side[d]] < here && (way < 0 || d == now)) way = d;
        if (way < 0) return -1;
        int32_t off = way & 1 ? dz : dx, along = way == 0 ? -dz : way == 1 ? -dx : way == 2 ? dz : dx;
        if (off > speed || off < -speed) {                /* first to the middle of its square, across */
            way = way & 1 ? (off < 0 ? 0 : 2) : (off < 0 ? 1 : 3);
            *calls = (off < 0 ? -off : off) / speed;
        } else {                                          /* on its middle line: a way between two things is just as wide as it */
            MEM_W32(rec + (way & 1 ? 64 : 56), (uint32_t)(way & 1 ? z + off : x + off));
            int n = 1, to = at + side[way];
            while (n < 4 && f->steps[to] && f->steps[to + side[way]] < f->steps[to]) { to += side[way]; n++; }
            *calls = (n * FIELD / 2 + along) / speed;
        }
    }
    if (*calls < 1) *calls = 1;
    if (*calls > every) *calls = every;
    return way;
}
