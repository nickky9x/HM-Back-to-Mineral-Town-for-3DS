/* Riding off the farm (horsefree).
 *
 * The game keeps the horse on the farm: the ways out (800CD9A0) let a rider through to the area 0 or the stable alone,
 * and its pictures are loaded on the farm and in the stable (8010B67C, 800BD238 ask for the kind of area 1 or 3). Their
 * places in memory and in the VRAM are its own in every area, and what moves and draws it asks only whether its area
 * (+48) is the one shown. So with the option:
 * - he rides through every way to an open-air area (their numbers are under 80); at a building's door he gets off by
 *   himself, as with the button;
 * - the horse's area goes along; left somewhere it stays on the spot (it would wander) till he comes back, and comes
 *   when whistled for (ZL) if he is in the same area;
 * - a scene that begins off the farm finds him on foot, the horse beside him, and so does an area that is no place for it;
 * - at the end of the day it is back in the stable. */
#include "psx.h"
#include "psx_recomp.h"
#include <string.h>

#define AREA_KIND 0x800A0466u
#define AREA 0x800A046Cu
#define AREA_STEP 0x800A0490u
#define MENU_FLAGS 0x8006C844u
#define MENU_ON 0x08000000u
#define HORSE 0x80075AD4u
#define GROWN 351
#define PLACE 48u
#define GOING 0x2000u                    /* +52: it goes to a goal */
#define PLAYER 0x80071A00u
#define FLAGS (PLAYER + 108u)
#define DOES (PLAYER + 60u)
#define WAY (PLAYER + 56u)
#define RIDING 0x100u
#define LED 0x00800000u                  /* a scene has him */
#define FARM 1
#define STABLE 3
#define BEACH 44
#define GET_OFF 58u
#define ACT 0x800C70CCu                  /* a0 the player, a1 what to do, a2 its picture, a3 -2 */
#define PUT_DOWN 0x800CF314u             /* the horse a0 to the area at a1 and the place at a2 */
#define TRAIL 0x800CDF4Cu                /* what follows him begins anew here */
#define SCENE_FRAMES 8
#define HORSE_DOES 0x8010B57Cu           /* gives the horse something to do */
#define LOOKS_ABOUT 1

static int free_now(void) { return g_cfg.horsefree && !g_view2_run && MEM_R16(HORSE) == GROWN; }
static int riding(void) { return (MEM_R32(FLAGS) & RIDING) != 0; }
int horse_ridden(void) { return free_now() && riding(); }
static int open_air(int area) { return area >= 0 && area < 80; }

static void call(CPU *c, uint32_t f, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t regs[32], hi = c->hi, lo = c->lo;
    memcpy(regs, c->r, sizeof regs);
    c->r[29] -= 0x80;
    c->r[4] = a0;
    c->r[5] = a1;
    c->r[6] = a2;
    c->r[7] = a3;
    call_addr(c, f);
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
}

static int horse_sent;                   /* its pictures are in this area's video memory */
/* the kind of the area shown, as the horse's pictures are asked for: the farm's where it is, or comes along */
uint32_t horse_kind(uint32_t kind) {
    if (!free_now() || kind == FARM || kind == STABLE || !open_air((int)MEM_R32(AREA))) return kind;
    return riding() || MEM_R16(HORSE + PLACE) == kind ? kind == BEACH ? STABLE : FARM : kind;
}
/* Its pictures' place, (576, 0) 128 by 255, is the beach's own there (Zack's door): moved to (704, 256), which that area leaves empty,
 * as the game moves them in the stable (entry of 80017200 and 80015868, a1, a2 the pictures', a3, sp + 16 the colours'). Elsewhere
 * that place keeps 50 things packed for the scenes 351-400 (800E351C); gone, they are read from the disc as the others */
void horse_moved(CPU *c) {
    if ((c->r[31] != 0x800BD320u && c->r[31] != 0x8010B74Cu) || MEM_R16(AREA_KIND) != BEACH || g_view2_run) return;
    c->r[5] = 128;
    c->r[6] = 256;
    c->r[7] = 128;
    MEM_W32(c->r[29] + 16, 256);
}
void horse_scenes_kept(void) { horse_sent = 0; }     /* 800E3CDC: they are put there, with each area */
void horse_sends(void) { horse_sent = MEM_R16(AREA_KIND) != BEACH && MEM_R16(AREA_KIND) != STABLE; }
int horse_over_scenes(void) { return horse_sent && !g_view2_run; }

/* a way out he comes to on horseback (800CDA9C: v0 the area behind): 0 lets him through */
uint32_t horse_way(uint32_t to) { return free_now() && open_air((int16_t)to) ? 0 : to; }

/* Off the farm the game does not move it (the animals' ground, 800BE5A0, is the farm's alone): here it goes as the
 * player does, by the ground's own edges (800BDB88 pushes a point back in). Two goings: aside from a door he got off
 * at, so the way in is free, and to him when he whistles, by the longer way first; held up, it stands by him at once. */
#define EDGES 0x800BDB88u
#define STEP 14
#define ASIDE 700
#define RUN 24                           /* as on the farm (8010C0C0); with all its hearts RUN_MOST */
#define RUN_MOST 34
#define HEARTS (HORSE + 22u)             /* 0-255 */
#define RANDOM 0x80012A34u
#define WALKS_AT 0x8010C0CCu             /* its walk to a goal comes back here */
#define BY_HIM 420                       /* near enough */
#define HELD_UP 45
enum { STANDS, GETS_OFF, STEPS_ASIDE, COMES };
static int doing, way, left_to_go, held, from_door;
static const int8_t DX[4] = { 0, -1, 0, 1 }, DZ[4] = { -1, 0, 1, 0 };     /* the ways: 0 z down, 1 x down, 2 z up, 3 x up */
static int32_t at_x(void) { return (int32_t)MEM_R32(HORSE + 56); }
static int32_t at_z(void) { return (int32_t)MEM_R32(HORSE + 64); }
static int32_t size(int32_t v) { return v < 0 ? -v : v; }

static int hearts(void) { int h = (int16_t)MEM_R16(HEARTS); return h < 0 ? 0 : h > 255 ? 255 : h; }
static int pace(void) { return RUN + (RUN_MOST - RUN) * hearts() / 255; }
/* its going on the farm (800D12B8: a0 who, a1 how fast): by its hearts too */
void horse_speed(CPU *c) { if (free_now() && c->r[4] == HORSE && c->r[31] == WALKS_AT && c->r[5] == RUN) c->r[5] = (uint32_t)pace(); }

/* so far that way from where it stands: how far it gets (put: and goes there) */
static int32_t go(CPU *c, int d, int32_t far, int put) {
    uint32_t p = c->r[29] - 0x200u;
    int32_t x = at_x(), z = at_z();
    MEM_W32(p, (uint32_t)(x + DX[d] * far));
    MEM_W32(p + 4, MEM_R32(HORSE + 60));
    MEM_W32(p + 8, (uint32_t)(z + DZ[d] * far));
    MEM_W32(p + 12, 0);
    uint32_t sp = c->r[29];
    c->r[29] = sp - 0x240u;
    call(c, EDGES, p, 0xE080u, 0, 0);
    c->r[29] = sp;
    int32_t nx = (int32_t)MEM_R32(p), nz = (int32_t)MEM_R32(p + 8), got = (nx - x) * DX[d] + (nz - z) * DZ[d];
    if (put && size(nx - x) <= 2 * far && size(nz - z) <= 2 * far) for (uint32_t k = 0; k < 12; k += 4) MEM_W32(HORSE + 56 + k, MEM_R32(p + k));
    return got;
}

static const uint8_t TURN[3] = { 2, 3, 1 };      /* which side it steps to, from the way he faced */
static void stop(void) {
    doing = STANDS;
    MEM_W32(HORSE + 52, MEM_R32(HORSE + 52) & ~GOING);
    MEM_W16(HORSE + 36, 0);
}

static void move(CPU *c) {
    int kind = MEM_R16(AREA_KIND);
    if (doing == GETS_OFF) {
        if (riding()) { if (MEM_R16(DOES) != GET_OFF) doing = STANDS; return; }
        doing = STANDS;
        MEM_W16(HORSE + 44, 300);            /* what it did is over */
        for (int k = 0; k < 3 && doing == STANDS; k++) {
            way = (from_door + TURN[k]) & 3;
            if (go(c, way, 300, 0) >= 200) { doing = STEPS_ASIDE; left_to_go = ASIDE; }
        }
    }
    if (kind == FARM || kind == STABLE || MEM_R16(HORSE + PLACE) != kind) { if (doing != STEPS_ASIDE || MEM_R16(HORSE + PLACE) != kind) { doing = STANDS; return; } }
    if (doing == STANDS) return;
    if (riding()) { stop(); return; }
    if (doing == STEPS_ASIDE) {
        left_to_go -= STEP;
        if (left_to_go < 0 || go(c, way, STEP, 1) < STEP / 2) stop();
        return;
    }
    int32_t dx = (int32_t)MEM_R32(PLAYER + 256) - at_x(), dz = (int32_t)MEM_R32(PLAYER + 264) - at_z();
    if (size(dx) + size(dz) < BY_HIM + 80) { stop(); return; }
    int wx = dx < 0 ? 1 : 3, wz = dz < 0 ? 0 : 2, first = size(dx) >= size(dz) ? wx : wz, other = first == wx ? wz : wx;
    int32_t over = first == wx ? size(dz) : size(dx);
    int32_t run = pace();
    way = first;
    if (go(c, first, run, 1) >= run / 2) { held = 0; return; }
    if (over >= run && (way = other, go(c, other, run, 1) >= run / 2)) { held = 0; return; }
    if (++held < HELD_UP) return;
    int side = ((MEM_R16(WAY) & 3) + 2) & 3;                  /* behind him, as he looks */
    for (uint32_t k = 0; k < 12; k += 4) MEM_W32(HORSE + 56 + k, MEM_R32(PLAYER + 256 + k));
    for (int k = 0; k < 4; k++, side = (side + 1) & 3) if (go(c, side, BY_HIM, 0) >= BY_HIM - 100) { go(c, side, BY_HIM, 1); break; }
    way = (side + 2) & 3;
    stop();
}

/* he whistles for it (800D2764 with a0 = 2): off the farm it comes this way. Whether it hears is
 * the game's own draw (8010B994): one time in two with no heart, always from 100 of 255. 1: done here */
int horse_whistled(uint32_t what) {
    int kind = MEM_R16(AREA_KIND);
    if (what != 2 || !free_now() || kind == FARM || kind == STABLE || !open_air((int)MEM_R32(AREA))) return 0;
    if (!riding() && MEM_R16(HORSE + PLACE) == kind && (int)between_call(&g_cpu, RANDOM, 200, 0) < hearts() + 100) { doing = COMES; held = 0; }
    return 1;
}

/* it is about to be drawn (8010B0E8): the picture of its going */
void horse_look(void) {
    if (!free_now() || (doing != STEPS_ASIDE && doing != COMES)) return;
    MEM_W16(HORSE + 36, 3);
    MEM_W16(HORSE + 34, (uint16_t)way);
}

static void on_foot(CPU *c, int here);
/* ... and one he may not take (800CDD48: a0 the way it faces, v1 his; v0 the way out, +0 its flags): he gets off. One that
 * takes who walks into it, without the button (the mine's mouth), he is through at once: the hop off the horse left him short of it */
#define WITH_BUTTON(flags) (((flags) & 0x1200) == 0x1000)
uint32_t horse_door(CPU *c, uint32_t faces) {
    if (!free_now() || !riding() || faces != c->r[3] || MEM_R16(DOES) == GET_OFF) return faces;
    if (!WITH_BUTTON(MEM_R16(c->r[2]))) {
        MEM_W16(HORSE + PLACE, MEM_R16(AREA_KIND));
        on_foot(c, 1);
        for (int k = 0; k < 3; k++) if (go(c, (int)(faces + TURN[k]) & 3, 300, 0) >= 200) { go(c, (int)(faces + TURN[k]) & 3, ASIDE, 1); break; }
        return faces ^ 1u;
    }
    call(c, ACT, PLAYER, GET_OFF, 176, (uint32_t)-2);
    doing = GETS_OFF;
    from_door = (int)faces & 3;
    return faces ^ 1u;
}

/* what the horse does next (8010B8DC): off the farm it stands (1), looking about. 1: done here */
int horse_waits(CPU *c) {
    int kind = MEM_R16(AREA_KIND);
    if (!free_now() || kind == FARM || kind == STABLE) return 0;
    if (MEM_R16(HORSE + 38) != LOOKS_ABOUT) call(c, HORSE_DOES, HORSE, LOOKS_ABOUT, 0, 0);
    return 1;
}

/* off its back, by it and looking its way */
int horse_by(void) {
    if (!free_now() || riding() || MEM_R16(HORSE + PLACE) != MEM_R16(AREA_KIND)) return 0;
    int32_t dx = at_x() - (int32_t)MEM_R32(PLAYER + 256), dz = at_z() - (int32_t)MEM_R32(PLAYER + 264);
    int d = MEM_R16(WAY) & 3;
    return size(dx) + size(dz) < 800 && dx * DX[d] + dz * DZ[d] > 0;
}

/* off its back at once, for a scene: he stands (ACT leaves him busy with what never ends: a scene's first step waited for him for ever) */
#define BUSY_ACT 0x20000000u
#define IDLE 0x04000000u
#define EVENT_STATE 0x800742ACu          /* word: 0 no event, 1 it runs */
static void on_foot(CPU *c, int here) {
    MEM_W32(FLAGS, MEM_R32(FLAGS) & ~(RIDING | 0x80u));
    if (here) call(c, PUT_DOWN, HORSE, PLAYER + 252u, PLAYER + 256u, 0);
    call(c, ACT, PLAYER, 1, MEM_R16(WAY), (uint32_t)-2);
    call(c, TRAIL, PLAYER, 0, 0, 0);
    MEM_W32(FLAGS, (MEM_R32(FLAGS) & ~BUSY_ACT) | IDLE);
}
/* entry of 800F12D0, a scene is asked for: on foot before it begins (on the farm the game's own way) */
static int rides_own;
void horse_scene_asked(CPU *c) {
    int kind = MEM_R16(AREA_KIND);
    if (!free_now() || !riding() || !rides_own || MEM_R32(AREA_STEP) || kind == FARM || kind == STABLE || !open_air((int)MEM_R32(AREA))) return;
    MEM_W16(HORSE + PLACE, (uint16_t)kind);
    on_foot(c, 1);
}
/* the farm's frame */
void horse_tick(CPU *c) {
    static int scene, was_up, own;           /* own: he got on by himself, not put there by a scene (the race) */
    static int meanwhile;                    /* ... while a scene waits for him with his hands free (to be spoken to, or left) */
    horse_box_tick();
    if (!riding()) own = meanwhile = 0;
    else if (!own && !was_up && !((MEM_R32(MENU_FLAGS) & MENU_ON) && (MEM_R32(FLAGS) & LED))) { own = 1; meanwhile = MEM_R32(EVENT_STATE) != 0; }
    was_up = riding();
    rides_own = own;
    if (free_now() && !MEM_R32(AREA_STEP)) move(c);
    if (g_view2_run || MEM_R16(HORSE) != GROWN || !own || MEM_R32(AREA_STEP)) { scene = 0; return; }
    int kind = MEM_R16(AREA_KIND), here = open_air((int)MEM_R32(AREA));
    if (kind == FARM || kind == STABLE) { if (g_cfg.horsefree) MEM_W16(HORSE + PLACE, (uint16_t)kind); scene = 0; return; }
    if (here) MEM_W16(HORSE + PLACE, (uint16_t)kind);
    scene = (MEM_R32(MENU_FLAGS) & MENU_ON) && (MEM_R32(FLAGS) & LED) ? scene + 1 : 0;
    if (!MEM_R32(EVENT_STATE)) meanwhile = 0;
    else if (!meanwhile || (MEM_R32(FLAGS) & LED)) scene = SCENE_FRAMES;
    if (here && scene < SCENE_FRAMES && g_cfg.horsefree) return;            /* (turned off on the way: on foot) */
    on_foot(c, here);
    scene = 0;
}

/* the day ends: home */
void horse_night(void) {
    int at = MEM_R16(HORSE + PLACE);
    if (MEM_R16(HORSE) != GROWN || at == FARM || at == STABLE) return;     /* (the option off by now: home all the same) */
    MEM_W32(FLAGS, MEM_R32(FLAGS) & ~(RIDING | 0x80u));
    MEM_W16(HORSE + PLACE, STABLE);          /* where a new one stands (8010B778) */
    MEM_W32(HORSE + 56, 460);
    MEM_W32(HORSE + 60, 0);
    MEM_W32(HORSE + 64, 600);
    MEM_W32(HORSE + 52, MEM_R32(HORSE + 52) & ~GOING);
}

/* entry of 800CBE2C (a0 a thing that flies: +2 the item, +36 where): has it hit the horse? The game looks on the farm alone. 1: it has,
 * and it is in its bag */
int horse_hit(CPU *c) {
    uint32_t at = c->r[4];
    int kind = MEM_R16(AREA_KIND);
    if (!free_now() || riding() || kind == FARM || kind == STABLE || MEM_R16(HORSE + PLACE) != kind) return 0;
    if (size((int32_t)MEM_R32(at + 36) - at_x()) > 260 || size((int32_t)MEM_R32(at + 44) - at_z()) > 260) return 0;
    if (!horse_box_take(MEM_R16(at + 2))) return 0;
    call(c, 0x8001FABCu, 19, 0, 0, 0);
    call(c, 0x800CCBE8u, at, 0, 0, 0);
    return 1;
}
