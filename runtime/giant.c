/* Giant crops (soscrops), as Harvest Moon DS has them: a vegetable that ripens outside in a square of four ripe ones of its
 * kind may, once in 255, grow into one with them. It can't be picked; as soon as he comes out of his house Thomas and Zack
 * fetch it with a cart and pay ten times its price: all there are at once (not on a festival nor in a storm: the day after).
 *
 * On the field it is a thing of ours (ITEM_GIANT) on each of the four squares, with which vegetable (+4) and which of the four
 * (+5). Its picture is the vegetable's own, twice as big. The scene is the game's: an event that brings their pictures (12, the farm's first day)
 * is started and, once loaded, its commands (16 bytes each at 8006E910, run by 800E40CC) are written over with ours. The
 * cart is drawn here (its horse is the farm's, in other colours). */
#include "psx.h"
#include "psx_recomp.h"
#include "gpu.h"
#include <stdio.h>
#include <string.h>
#include "cart_art.h"

#define GIANT ((int)NEW_ITEM + ITEM_GIANT)
#define FIELD 0x80071DFCu
#define COLS 45
#define ROWS 25
#define CELL(c, r) (FIELD + (uint32_t)((r) * COLS + (c)) * 8)
#define KINDS 17
#define RANDOM 0x80012A34u
#define ODDS 255
#define TIMES 10
#define DATE 0x80070CF0u                 /* halfwords: year, season, day, weekday, hour, minute */
#define WEATHER 0x8007AD00u              /* 0 fine, 1 rain, 2 snow, 3 a hurricane, 4 a blizzard */
#define FESTIVAL 0x800C1224u             /* (season, day) */
#define AREA_KIND 0x800A0466u
#define AREA_STEP 0x800A0490u
#define FARM 1
#define PLAYER 0x80071A00u
#define PLAYER_POS 0x80071B00u
#define PLAYER_STATE 0x80071A6Cu
#define NOT_NOW (0x20801870u | 0x4000014Au)
#define MENU_FLAGS 0x8006C844u
#define MENU_ON 0x18800000u
#define MONEY 0x80071A5Cu
#define ITEM_VALUE 0x800D603Cu
#define SOUND 0x8001FABCu
#define GOOD_SOUND 19
#define START_EVENT 0x800F12D0u
#define EVENT 12u                        /* (the first one with both; as a repeated one: its flag stays) */
#define EVENT_STATE 0x800742ACu          /* word: 0 no event, 1 it runs */
#define SCRIPT 0x8006E910u
#define NOW_AT 0x801291B4u               /* -> the command it is at */
#define THOMAS 17
#define ZACK 26
#define WHO(k) (0x80076220u + (uint32_t)(k) * 0x1D4u)       /* a villager's: +96 x, +104 z */
#define HORSE 0x80075AD4u
#define GROWN 351
#define HORSE_CELS 0x8007B01Cu           /* the places of the horse's pictures in the VRAM: x, y, words, lines */
#define LOAD_HORSE 0x800BD238u
#define REC(k) (0x80105800u + (uint32_t)(k) * 48)            /* (sprinkler.c's posts are the first two) */
#define DATA(k) (0x80105980u + (uint32_t)(k) * 200)
#define SLOTS 3
#define CART (2 + SLOTS)
#define TEAM (CART + 1)
#define PAL_X 960
#define WORK 0x8001CFF0u
#define PROJECT 0x800F5888u
#define DRAW_PICTURE 0x80015EE8u
#define DRAW_TURNED 0x80016054u
#define OPEN_PICTURE 0x80015704u

static int half(uint32_t at) { return (int16_t)MEM_R16(at); }
static int today(void) { return half(DATE) * 120 + half(DATE + 2) * 30 + half(DATE + 4); }
static int product_of(int k) { return k < 15 ? 65 + k : (int)NEW_ITEM + (k == 15 ? ITEM_ADZUKI : ITEM_CHILI); }
static int kind_of(int product) { return product >= 65 && product < 80 ? product - 65 : product == (int)NEW_ITEM + ITEM_ADZUKI ? 15 : 16; }
static const char *const NAME[KINDS] = { "turnip", "potato", "cucumber", "strawberry", "cabbage", "tomato", "corn", "onion", "pumpkin", "pineapple", "eggplant", "carrot", "sweet potato", "spinach", "green pepper", "adzuki bean", "chili pepper" };

/* ------------------------------------------------------------------ it grows */
static uint8_t was_ripe[ROWS * COLS];
static int ripe_at(int c, int r) {              /* 1 + the vegetable ripe there */
    uint32_t at = CELL(c, r);
    int ripe = 0, p = crop_product((int16_t)MEM_R16(at), &ripe);
    return p && MEM_R8(at + 4) >= ripe ? 1 + kind_of(p) : 0;
}
/* the night's growing (800D7B8C), before and after */
void giant_before(void) {
    if (g_view2_run) return;
    for (int i = 0; i < ROWS * COLS; i++) was_ripe[i] = (uint8_t)ripe_at(i % COLS, i / COLS);
}
static void make(int c, int r, int k) {
    for (int i = 0; i < 4; i++) {
        uint32_t at = CELL(c + (i & 1), r + (i >> 1));
        MEM_W16(at, (uint16_t)GIANT);
        MEM_W8(at + 4, (uint32_t)k);
        MEM_W8(at + 5, (uint32_t)i);
        MEM_W16(at + 6, 0);
    }
    if (!MEM_R16(KEPT_GIANT)) MEM_W16(KEPT_GIANT, (uint16_t)(today() + 1));     /* (the day they come) */
    LOGI("giant: a %s at %d,%d (day %d)", NAME[k], c, r, today());
}
void giant_night(void) {
    static const int8_t FROM[4][2] = { { 0, 0 }, { -1, 0 }, { 0, -1 }, { -1, -1 } };
    if (!g_cfg.soscrops || g_view2_run) return;
    for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) {
        int k = ripe_at(c, r);
        if (!k || was_ripe[r * COLS + c]) continue;
        if (between_call(&g_cpu, RANDOM, ODDS, 0) % ODDS && !mine_sure()) continue;
        for (int i = 0; i < 4; i++) {
            int x = c + FROM[i][0], y = r + FROM[i][1];
            if (x < 0 || y < 0 || x + 1 >= COLS || y + 1 >= ROWS) continue;
            if (ripe_at(x, y) != k || ripe_at(x + 1, y) != k || ripe_at(x, y + 1) != k || ripe_at(x + 1, y + 1) != k) continue;
            make(x, y, k - 1);
            break;
        }
    }
}

/* ------------------------------------------------------------------ its picture */
static void send(int x, int y, int w, int h, const uint16_t *v) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)y << 16 | (uint32_t)x);
    gpu_write_gp0((uint32_t)h << 16 | (uint32_t)w);
    for (int i = 0; i < w * h; i += 2) gpu_write_gp0(v[i] | (uint32_t)v[i + 1] << 16);
}
static int dot(const uint8_t *p, int x, int y) { x = x < 0 ? 0 : x > 31 ? 31 : x; y = y < 0 ? 0 : y > 31 ? 31 : y; return p[y * 16 + x / 2] >> (x & 1) * 4 & 15; }
/* twice as big, its slants kept (scale2x), its lowest dot on the last row */
static void twice(const uint8_t *from, uint8_t *to) {
    int low = 31;
    while (low > 0) { int some = 0; for (int x = 0; x < 16; x++) some |= from[low * 16 + x]; if (some) break; low--; }
    memset(to, 0, 32 * 64);
    for (int y = 0; y <= low; y++) for (int x = 0; x < 32; x++) {
        int b = dot(from, x, y - 1), d = dot(from, x - 1, y), e = dot(from, x, y), f = dot(from, x + 1, y), h = dot(from, x, y + 1), q[4] = { e, e, e, e };
        if (b != h && d != f) { q[0] = d == b ? d : e; q[1] = b == f ? f : e; q[2] = d == h ? d : e; q[3] = h == f ? f : e; }
        for (int i = 0; i < 4; i++) {
            int px = x * 2 + (i & 1), py = y * 2 + (i >> 1) + (31 - low) * 2;
            to[py * 32 + px / 2] |= (uint8_t)(q[i] << (px & 1) * 4);
        }
    }
}
static int slot_kind[SLOTS] = { -1, -1, -1 };
static uint8_t big[KINDS][32 * 64];
static uint16_t big_pal[KINDS][16];
static uint8_t have[KINDS];
static uint32_t picture(int k) {
    static const uint16_t AT[SLOTS][2] = { { 992, 0 }, { 984, 64 }, { 1000, 64 } };
    int s = -1;
    for (int i = 0; i < SLOTS; i++) if (slot_kind[i] == k) return REC(2 + i);
    for (int i = SLOTS; i-- > 0;) if (slot_kind[i] < 0) s = i;
    if (s < 0) return 0;                            /* (a fourth kind at once: not seen) */
    if (!have[k]) {
        uint8_t whole[512];
        if (!item_dots(product_of(k), whole, big_pal[k])) return 0;
        twice(whole, big[k]);
        have[k] = 1;
    }
    if (!own_picture_sized(REC(2 + s), DATA(2 + s), big[k], 16, 64, big_pal[k], AT[s][0], AT[s][1], 39 + s) ) return 0;
    slot_kind[s] = k;
    return REC(2 + s);
}
static uint32_t call6(CPU *c, uint32_t f, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t s4, uint32_t s5) {
    uint32_t regs[32], hi = c->hi, lo = c->lo;
    memcpy(regs, c->r, sizeof regs);
    c->r[29] -= 0x80;
    MEM_W32(c->r[29] + 16, s4);
    MEM_W32(c->r[29] + 20, s5);
    c->r[4] = a0; c->r[5] = a1; c->r[6] = a2; c->r[7] = a3;
    call_addr(c, f);
    uint32_t v = c->r[2];
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
    return v;
}
static void draw(CPU *c, uint32_t rec, int x, int z, int dx, int dy, int before) {
    MEM_W16(WORK, (uint16_t)x);
    MEM_W16(WORK + 2, (uint16_t)-100);
    MEM_W16(WORK + 4, (uint16_t)z);
    if (!rec || !call6(c, PROJECT, WORK, WORK + 8, 0, 0, 0, 0)) return;
    uint32_t list = MEM_R32(MEM_R32(0x8005E3C0u) + 288u) + (((MEM_R32(WORK + 16) >> 2) - (uint32_t)before) << 2);
    if (rec == REC(TEAM)) {                     /* (half its ways are the other half's pictures turned round, which the plain drawing does not do) */
        uint32_t sp = c->r[29];
        c->r[29] = sp - 0x40;
        MEM_W32(c->r[29] - 0x80 + 24, (uint32_t)(int32_t)(int16_t)(half(WORK + 12) + dy));
        MEM_W32(c->r[29] - 0x80 + 28, MEM_R32(rec + 8));
        MEM_W32(c->r[29] - 0x80 + 32, 0);
        MEM_W32(c->r[29] - 0x80 + 36, 64);
        call6(c, DRAW_TURNED, list, MEM_R32(MEM_R32(0x8005E3C0u) + 280u), rec, MEM_R8(rec + 4), MEM_R8(rec + 5), (uint32_t)(int32_t)(int16_t)(half(WORK + 8) + dx));
        c->r[29] = sp;
        return;
    }
    call6(c, DRAW_PICTURE, list, rec, 0, 0, (uint16_t)(half(WORK + 8) + dx), (uint16_t)(half(WORK + 12) + dy));
}

/* ------------------------------------------------------------------ the scene */
enum { NO, ASKED, RUNS };
enum { C_HIDDEN, C_WAITS, C_LIFTED, C_LOADED, C_GOES };
#define UP 2                             /* the way the cart looks and all leave: the farm's gate */
#define LIFT 36                          /* frames for the crop from the ground to the cart */
static int lift, zack_from, cart_from;
static int scene, waited, g_col, g_row, g_kind, cart, cart_x, cart_z, cart_there, texts, last_text, price, foal, taken;
static int32_t stood[3];
static int home_x(void) { return g_col * 400 - 3850; }      /* the middle of the four */
static int home_z(void) { return 1250 - (g_row + 1) * 400; }
#define CART_X (home_x() - 840)
static int at_command;
static int find_one(void) {
    for (int r = 0; r < ROWS - 1; r++) for (int c = 0; c < COLS - 1; c++) if (half(CELL(c, r)) == GIANT && !MEM_R8(CELL(c, r) + 5)) { g_col = c; g_row = r; g_kind = MEM_R8(CELL(c, r) + 4) % KINDS; return 1; }
    return 0;
}
/* (its address hidden from the compiler: folded into the RAM's own it makes a relocation the .3dsx has no word for) */
static uint32_t square(int i) { uint32_t at = FIELD + (uint32_t)i * 8; __asm__("" : "+r"(at)); return at; }
/* all there are, in one trip */
static int how_many(int *worth) {
    int n = 0;
    *worth = 0;
    for (int i = 0; i < ROWS * COLS; i++) {
        uint32_t at = square(i);
        if (half(at) != GIANT || MEM_R8(at + 5)) continue;
        n++;
        *worth += (int)between_call(&g_cpu, ITEM_VALUE, (uint32_t)product_of(MEM_R8(at + 4) % KINDS) & 0xFFFFu, 0) * TIMES;
    }
    return n;
}
static void take_away(void) {
    for (int i = 0; i < ROWS * COLS; i++) {
        uint32_t at = square(i);
        int ground = half(at + 2);
        if (half(at) != GIANT) continue;
        for (uint32_t k = 0; k < 8; k++) MEM_W8(at + k, 0);
        if (ground >= 359 && ground <= 363) { MEM_W16(at, (uint16_t)(ground == 363 || ground == 361 ? 361 : 360)); MEM_W16(at + 2, (uint16_t)(ground == 361 || ground == 363 ? 361 : 360)); }
    }
}
static void pay(void) {
    if (!price) return;
    MEM_W32(MONEY, MEM_R32(MONEY) + (uint32_t)price);
    MEM_W16(KEPT_GIANTS, (uint16_t)(MEM_R16(KEPT_GIANTS) + taken));
    between_call(&g_cpu, SOUND, GOOD_SOUND, 0);
    price = 0;
    MEM_W16(KEPT_GIANT, 0);
}

static const uint16_t *vram_at(int x, int y, int w, int h) {
#ifdef __3DS__
    return gpu_vram_rect(x, y, w, h) + y * 1024 + x;
#else
    (void)w, (void)h;
    return gpu_vram() + y * 1024 + x;
#endif
}
static int team_there, wheel_at, horse_lent;
/* its wheels turned by k eighths of the way from a spoke to the next */
#define WHEEL_STEPS 4
static void turned(int k, uint8_t *to) {
    static const float AT[2][2] = { { 44.0f, 45.5f }, { 57.0f, 38.5f } }, COS[WHEEL_STEPS] = { 1, .924f, .707f, .383f }, SIN[WHEEL_STEPS] = { 0, .383f, .707f, .924f };
    memcpy(to, CART_DOTS, sizeof CART_DOTS);
    if (!k) return;
    for (int w = 0; w < 2; w++) for (int y = (int)AT[w][1] - 6; y <= (int)AT[w][1] + 6; y++) for (int x = (int)AT[w][0] - 5; x <= (int)AT[w][0] + 5; x++) {
        float u = ((float)x + .5f - AT[w][0]) / 6.0f, v = ((float)y + .5f - AT[w][1]) / 7.4f;
        if (u * u + v * v > .5f) continue;
        int fx = (int)(AT[w][0] + (u * COS[k] + v * SIN[k]) * 6.0f), fy = (int)(AT[w][1] + (v * COS[k] - u * SIN[k]) * 7.4f);
        int dots = CART_DOTS[fy * CART_W * 2 + fx / 2] >> (fx & 1) * 4 & 15;
        uint8_t *at = &to[y * CART_W * 2 + x / 2];
        *at = (uint8_t)(x & 1 ? (*at & 15) | dots << 4 : (*at & 240) | dots);
    }
}
static void cart_picture(void) {
    static uint8_t dots[sizeof CART_DOTS];
    turned(wheel_at, dots);
    cart_there = own_picture_sized(REC(CART), DATA(CART), dots, CART_W, CART_H, CART_PAL, 960, 64, 37);
}
/* its horse is the farm's, drawn by the game's own pictures of it in the colours of a work horse: a record of its own, its
 * colours' place moved from the horse's to ours */
#define HORSE_DATA 0x8007AFF8u
#define STANDS 0
#define WALKS_UP 3                       /* the horse's: 1 + the way */
#define SET_ACT 0x80015840u
#define SET_WAY 0x8001585Cu
#define NEXT_FRAME 0x800158E4u
static void team_does(int act) {
    if (!team_there) return;
    between_call(&g_cpu, SET_ACT, REC(TEAM), (uint32_t)act);
    between_call(&g_cpu, SET_WAY, REC(TEAM), act == STANDS ? UP : 0);
}
static void load_cart(void) {
    static const uint8_t BAY[9][4] = { { 2, 20, 16, 16 }, { 4, 40, 28, 24 }, { 7, 56, 34, 26 }, { 9, 78, 46, 32 }, { 12, 102, 60, 40 }, { 14, 124, 76, 48 }, { 6, 26, 50, 104 }, { 8, 40, 76, 152 }, { 10, 56, 104, 196 } };
    cart_picture();
    team_there = 0;
    if (MEM_R16(HORSE) != GROWN && !horse_lent) { horse_lent = 1; between_call(&g_cpu, LOAD_HORSE, 0, 0); if (MEM_R16(HORSE) == GROWN - 1) { foal = 1; MEM_W16(HORSE, 0); } }       /* (a foal's pictures are in the same place: it is away for the scene) */
    int px = MEM_R16(HORSE_CELS + 8), py = MEM_R16(HORSE_CELS + 10);
    if (MEM_R16(HORSE_DATA) != 14 || MEM_R16(HORSE_CELS + 12) != 16 || MEM_R16(HORSE_CELS + 14) != 1 || px > 1008 || py > 511) { LOGI("giant: no pictures of a horse (%d,%d)", px, py); return; }
    uint16_t pal[16];
    memcpy(pal, vram_at(px, py, 16, 1), sizeof pal);
    for (int i = 0; i < 9; i++) pal[BAY[i][0]] = (uint16_t)(0x8000 | BAY[i][1] >> 3 | (BAY[i][2] >> 3) << 5 | (BAY[i][3] >> 3) << 10);
    send(PAL_X, 38, 16, 1, pal);
    between_call(&g_cpu, OPEN_PICTURE, REC(TEAM), HORSE_DATA);
    MEM_W16(REC(TEAM) + 16, (uint16_t)(PAL_X - px));
    MEM_W16(REC(TEAM) + 18, (uint16_t)(38 - py));
    team_there = 1;
    team_does(cart == C_GOES ? WALKS_UP : STANDS);
}
/* (sprinkler.c's drawing; fresh: the pictures may be gone) */
void giant_draw(CPU *c, uint32_t fresh) {
    if (fresh) { for (int i = 0; i < SLOTS; i++) slot_kind[i] = -1; if (cart) load_cart(); }
    if (!MEM_R16(KEPT_GIANT) && !cart) return;
    for (int r = 0; r < ROWS - 1; r++) for (int k = 0; k < COLS - 1; k++) {
        uint32_t at = CELL(k, r);
        if (half(at) != GIANT || MEM_R8(at + 5)) continue;
        draw(c, picture(MEM_R8(at + 4) % KINDS), k * 400 - 3850, 1250 - (r + 1) * 400, 0, 0, 0);
    }
    if (cart && cart_there) {
        draw(c, team_there ? REC(TEAM) : 0, cart_x, cart_z, 40, -33, -4);
        if (cart == C_LIFTED) {
            int t = lift, high = 4 * t * (LIFT - t) * 46 / (LIFT * LIFT);
            draw(c, picture(g_kind), home_x() + (cart_x - home_x()) * t / LIFT, home_z() + (cart_z - home_z()) * t / LIFT, 4 * t / LIFT, -20 * t / LIFT - high, 3);
        }
        if (cart >= C_LOADED) draw(c, picture(g_kind), cart_x, cart_z, 4, -20, 2);
        draw(c, REC(CART), cart_x, cart_z, 0, 0, 0);
    }
}

static uint32_t put_at;
static void add(int op, int wait, int stay, int a, int b, int32_t x, int32_t z) {       /* stay: it is asked again until done */
    int n = (int)(put_at - SCRIPT) / 16;
    MEM_W8(put_at, (uint32_t)op); MEM_W8(put_at + 1, 255); MEM_W8(put_at + 2, stay ? (uint32_t)n : 255); MEM_W8(put_at + 3, (uint32_t)(wait || stay));
    MEM_W16(put_at + 4, (uint16_t)a); MEM_W16(put_at + 6, (uint16_t)b);
    MEM_W32(put_at + 8, (uint32_t)x); MEM_W32(put_at + 12, (uint32_t)z);
    put_at += 16;
}
static int here(void) { return (int)(put_at - SCRIPT) / 16; }
static int s_place, s_load, s_go, s_end;
static void fade(int in) { add(27, 1, 0, in, 48, 1, 0); add(27, 0, 1, in, 0, 0, 0); }      /* 1 the picture comes, 0 it goes (it is gone when an event starts) */
/* Thomas and Zack walk up side by side, a step of each a frame: the first's goes on to the second's, the second's back to the first's until done */
static void both_walk(int32_t to_first, int32_t to_second) {
    int n = (int)(put_at - SCRIPT) / 16;
    add(1, 0, 0, THOMAS, UP, to_first, UP + 1);
    add(1, 1, 1, ZACK, UP, to_second, UP + 1);
    MEM_W8(put_at - 16 + 2, (uint32_t)n);
}
static void text(int no) { add(2, 0, 1, 1, no, -1, 0); }     /* (the picture beside the words is that text's) */
#define THOMAS_LAUGHS 65
#define THOMAS_SMILES 64
#define ZACK_GRINS 881
/* the event's commands are in the memory (800E4078): ours over them */
void giant_script(void) {
    if (scene != ASKED || g_view2_run) return;
    int x = home_x(), z = home_z(), first = !MEM_R16(KEPT_GIANTS), up = g_row < 20;        /* they stand below it, or above at the field's end */
    int side = up ? z - 520 : z + 920, to = up ? 2 : 0;
    scene = RUNS;
    waited = 0;
    put_at = SCRIPT;
    texts = 0;
    last_text = -1;
    at_command = 0;
    add(35, 0, 0, THOMAS, ZACK, -1, -1);
    s_place = here();
    add(61, 0, 0, 0, 0, x - (up ? 60 : 420), side);
    add(64, 0, 0, to, 0, 0, 0);
    add(4, 0, 0, THOMAS, 0, x + 480, side);
    add(5, 0, 0, THOMAS, 0, 1, 1);
    add(4, 0, 0, ZACK, 0, x + 640, z + 100);
    add(5, 0, 0, ZACK, 0, 1, 1);
    add(6, 0, 0, THOMAS, 0, 0, 0);              /* (seen: he may not be) */
    add(6, 0, 0, ZACK, 0, 0, 0);
    fade(1);
    text(THOMAS_LAUGHS);
    if (first) text(THOMAS_SMILES);
    s_load = here();
    text(ZACK_GRINS);
    if (first) text(ZACK_GRINS);
    text(THOMAS_LAUGHS);
    add(1, 0, 1, ZACK, 1, CART_X + 480, 2);          /* to the horse, which he leads up */
    s_go = here();
    int32_t gone = z + 2600 < 2500 ? z + 2600 : 2500, some = (gone - z) * 2 / 3;
    both_walk(side + some, z + 100 + some);
    add(27, 1, 0, 0, 48, 1, 0);
    both_walk(side + gone - z, z + 100 + gone - z);
    add(27, 0, 1, 0, 0, 0, 0);
    s_end = here();
    add(12, 0, 0, THOMAS, 0, 0, 0);
    add(12, 0, 0, ZACK, 0, 0, 0);
    add(61, 0, 0, 0, 0, stood[0], stood[2]);
    fade(1);
    add(37, 0, 1, 0, 0, 0, 0);
    add(255, 0, 0, 0, 0, 0, 0);
}

static void worth(char *t, size_t most) {
    if (taken > 1) snprintf(t, most, "The %d of them are worth\n%dG. The whole village\nwill hear about this!", taken, price);
    else snprintf(t, most, "It's worth %dG. The whole\nvillage will hear about\nthis!", price);
}
static void words(char *t, size_t most, int n) {        /* the n-th text */
    static const char *const T[4] = { "Look at that! Another\ngiant %s! Well done!", "Good morning! We came for\nyour giant %s.", "The village talks of nothing\nbut your %s!", "What a %s! You\nhave green fingers." };
    static const char *const Z[4] = { "One, two... heave!\nThat is a heavy one!", "Leave it to me!\nUp it goes!", "Ha ha! My back will feel\nthis tomorrow!", "Easy now... Got it!" };
    int times = MEM_R16(KEPT_GIANTS);
    char name[12] = "";
    for (int i = 0; i < 9; i++) {
        int g = MEM_R16(PLAYER + (uint32_t)i * 2);
        char ch = g < 26 ? (char)('A' + g) : g >= 0x20 && g < 0x3A ? (char)('a' + g - 0x20) : g >= 0x40 && g < 0x4A ? (char)('0' + g - 0x40) : g == 0xFFFF || g >= 0x0F00 ? 0 : ' ';
        name[i] = ch;
        if (!ch) break;
    }
    if (times) {
        switch (n) {
        case 0: snprintf(t, most, T[(times - 1) & 3], NAME[g_kind]); return;
        case 1: snprintf(t, most, "%s", Z[(times - 1) & 3]); return;
        default: worth(t, most); return;
        }
    }
    switch (n) {
    case 0: snprintf(t, most, "My goodness! In all my years\nas Mayor, I've never seen\na %s this big!", NAME[g_kind]); break;
    case 1: snprintf(t, most, "Congratulations!"); break;
    case 2: snprintf(t, most, "Ha ha! I'll need all my\nmuscles for this one!"); break;
    case 3: snprintf(t, most, "You're a real farmer now,\n%s!", name); break;
    default: worth(t, most); break;
    }
}
void giant_text_loaded(void) {
    char t[160];
    if (scene != RUNS || g_view2_run) return;
    int now = (int)(MEM_R32(NOW_AT) - SCRIPT) / 16;
    if (now != last_text) { if (last_text >= 0) texts++; last_text = now; }
    words(t, sizeof t, texts);
    text_put_own(t);
}

static void over(void) {
    scene = NO;
    cart = C_HIDDEN;
    if (half(CELL(g_col, g_row)) == GIANT) take_away();
    pay();
    horse_lent = 0;
    if (foal) { MEM_W16(HORSE, GROWN - 1); between_call(&g_cpu, LOAD_HORSE, 1, 0); between_call(&g_cpu, OPEN_PICTURE, HORSE + 120, 0x8007AFF8u); foal = 0; }
}
#define NO_EVENTS 0x80070C88u            /* bit 0: a festival's day, no event starts (800F12D0) */
static int may_come(void) {
    if (!MEM_R16(KEPT_GIANT) || MEM_R16(AREA_KIND) != FARM || MEM_R32(AREA_STEP) || MEM_R32(EVENT_STATE)) return 0;
    if ((MEM_R32(PLAYER_STATE) & NOT_NOW) || (MEM_R32(MENU_FLAGS) & (MENU_ON | 0x08000000u))) return 0;
    if (today() < MEM_R16(KEPT_GIANT)) return 0;
    if (MEM_R32(NO_EVENTS) & 1u || half(WEATHER) > 2 || between_call(&g_cpu, FESTIVAL, MEM_R16(DATE + 2), MEM_R16(DATE + 4))) return 0;
    return 1;
}
static int come_now;
void giant_tick(CPU *c) {
    static int quiet;
    if (g_view2_run) return;
    if (scene == NO) {
        if (!MEM_R16(KEPT_GIANT)) return;
        if (come_now && MEM_R32(NO_EVENTS) & 1u) { come_now = 0; mine_says("Debug: they do not come on a festival's day."); }
        if (!may_come() && !(come_now && !(MEM_R32(PLAYER_STATE) & NOT_NOW) && !MEM_R32(EVENT_STATE) && !MEM_R32(AREA_STEP) && MEM_R16(AREA_KIND) == FARM)) { quiet = 0; return; }
        if (++quiet < 6) return;                    /* (he has just come) */
        quiet = come_now = 0;
        if (!find_one()) { MEM_W16(KEPT_GIANT, 0); return; }
        taken = how_many(&price);
        for (int i = 0; i < 3; i++) stood[i] = (int32_t)MEM_R32(PLAYER_POS + (uint32_t)i * 4);
        scene = ASKED;
        waited = 0;
        between_call(c, START_EVENT, EVENT, 1);
        return;
    }
    waited++;
    if (scene == ASKED) { if (waited > 900) { LOGE("giant: the scene did not start"); mine_says("Thomas and Zack took your giant crop."); over(); } return; }
    int now = (int)(MEM_R32(NOW_AT) - SCRIPT) / 16;
    if (!MEM_R32(EVENT_STATE)) { if (at_command || waited > 600) over(); return; }
    if (now < 0 || now > 60) return;
    at_command = now;
    if (cart == C_HIDDEN && now >= s_place && now < s_end) { cart = C_WAITS; cart_x = CART_X; cart_z = home_z() - 760; wheel_at = 0; load_cart(); }
    if (team_there && cart == C_GOES) between_call(c, NEXT_FRAME, REC(TEAM), 0);      /* (standing, its ways are its frames) */
    if (cart == C_WAITS && now >= s_load) { cart = C_LIFTED; lift = 0; take_away(); }
    if (cart == C_LIFTED && ++lift >= LIFT) { cart = C_LOADED; between_call(c, SOUND, 7, 0); }
    if (cart == C_LOADED && now >= s_go) { cart = C_GOES; pay(); cart_from = cart_z; zack_from = (int32_t)MEM_R32(WHO(ZACK) + 104); team_does(WALKS_UP); }
    if (cart == C_GOES) {                       /* with Zack, who leads the horse */
        cart_z = cart_from + (int32_t)MEM_R32(WHO(ZACK) + 104) - zack_from;
        int w = (cart_z - cart_from) / 50 % WHEEL_STEPS;
        if (w != wheel_at) { wheel_at = w; cart_picture(); }
    }
    if (now >= s_end) cart = C_HIDDEN;
}

/* ------------------------------------------------------------------ testing */
int giant_debug(int what) {
    static int next;
    int c = ((int32_t)MEM_R32(PLAYER_POS) + 4200) / 400, r = (1400 - (int32_t)MEM_R32(PLAYER_POS + 8)) / 400;
    if (what == DEBUG_CART) { if (!MEM_R16(KEPT_GIANT)) mine_says("Debug: no giant crop on the field."); else come_now = 1; return 1; }
    if (MEM_R16(AREA_KIND) != FARM || c < 0 || r < 0 || c >= COLS || r >= ROWS) { mine_says("Debug: stand on the farm's field."); return 0; }
    r += r < ROWS - 3 ? 2 : -3;
    if (c > COLS - 2) c = COLS - 2;
    if (what == DEBUG_GIANT) { make(c, r, next); char t[48]; snprintf(t, sizeof t, "Debug: a giant %s.", NAME[next]); mine_says(t); next = (next + 1) % KINDS; return 1; }
    /* four that ripen tonight (watered): of this season's */
    static const uint8_t SEEDS[4] = { 34, 41, 48, 48 };
    int seeds = SEEDS[MEM_R16(DATE + 2) & 3];
    for (int id = 34; id <= 54; id++) { int ripe, p = crop_product(id, &ripe); if (p == (int[]){ 65, 70, 76, 76 }[MEM_R16(DATE + 2) & 3]) seeds = id; }
    int ripe = 0;
    crop_product(seeds, &ripe);
    for (int i = 0; i < 4; i++) {
        uint32_t at = CELL(c + (i & 1), r + (i >> 1));
        MEM_W16(at, (uint16_t)seeds); MEM_W16(at + 2, 361); MEM_W8(at + 4, (uint32_t)(ripe - 1)); MEM_W8(at + 5, 30); MEM_W16(at + 6, 0);
    }
    mine_says("Debug: four that ripen tonight. Turn on Sure luck.");
    return 1;
}
