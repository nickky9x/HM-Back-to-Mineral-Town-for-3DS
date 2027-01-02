/* The mines of Friends of Mineral Town in this game's (bigmine): 255 floors each, rocks to break with the
 * hammer, ladders already in the ground, the jewels, the cursed tools' floors; and what comes with them: the
 * nine jewels that become a gem, the gems, the forge of the Mythic tools and the Teleport Stone.
 *
 * The game's mines are ten areas each (their first 245 the spring's, 234 the lake's, winter only; the kinds
 * 67 / 55) with the same 10 x 10 squares. Its record at 8012D110: +0 the floor, +4 / +6 where one came down,
 * +8 / +10 the ladder found, +12 a byte a floor (its ladder was found), +22 the squares (floor * 100 + x * 10
 * + y: 1 dug, 2 the ladder), +1024 flags. Here the game's floor is only ever 0 or 1 (1: any deeper one; the
 * squares of the one above, 0, keep the ladder up) and the true one is ours, kept below. The areas from the
 * second to the tenth take turns.
 *
 * A floor is made when its area is loaded (the end of 80112FA8): the rocks and the ladders. The hoe's dig
 * (80113310) asks its item from 80113A20 and rolls for a ladder at 8011353C: both answer from here. A rock is
 * drawn as the farm draws its field's stones (800D93C8: a point projected by 800F5888, a picture by 80015EE8)
 * with their own pictures (from the disc: whole, and the four of its breaking), and its square is solid as theirs
 * (800BE6E4). */
#include "psx.h"
#include "psx_recomp.h"
#include "gpu.h"
#include <string.h>
#include <stdio.h>
#include "mine_odds.h"
#include "chest_art.h"

#define MINE 0x8012D110u
#define SQUARES(floor, x, y) (MINE + 22u + (uint32_t)(floor) * 100u + (uint32_t)(x) * 10u + (uint32_t)(y))
#define TILES 0x8009E5F8u           /* words: the ground of each square (rows of 45) */
#define KIND 0x800A0464u            /* halfwords: the area's kinds */
#define AREA_WANTED 0x800A0470u
#define AREA_STEP 0x800A0490u
#define AREA_DATA 0x800A0378u
#define DOOR_TAKEN 0x801287F0u
#define DOOR_LAST 0x800A0380u
#define PLAYER 0x80071A00u
#define PLAYER_POS 0x80071B00u
#define FACING (PLAYER + 56)
#define PLAYER_STATE 0x80071A6Cu
#define NOT_NOW (0x20801870u | 0x4000014Au)
#define MENU_FLAGS 0x8006C844u
#define MENU_ON 0x18800000u
#define ITEM_HAND 0x80071A8Au
#define TOOL_HAND 0x80071A84u
#define BAG_TOOLS 0x80071A90u
#define BAG_ITEMS 0x80071AC0u
#define TOOLBOX 0x80070EC2u
#define CABINET 0x80071042u
#define MONEY 0x80071A5Cu
#define STAMINA (PLAYER + 18)
#define STAMINA_MOST (PLAYER + 20)
#define TIRED (PLAYER + 22)
#define BAG_LEVEL (PLAYER + 30)
#define DATE 0x80070CF0u            /* halfwords: year, season, day, weekday, hour, minute */
#define ITEM_TABLE 0x8004B1A4u
#define COINS (ITEM_TABLE + 102 * 40 + 18)        /* what the coins of the mine are worth (10) */
#define RANDOM 0x80012A34u
#define PLAY_SOUND 0x8001FABCu
#define GIVE_ITEM 0x800CB540u
#define LOAD_PICTURE 0x800D6A94u
#define DROP_PICTURE 0x800D666Cu
#define FLAG_GET 0x8001AF44u
#define FLAG_SET 0x8001AF70u
#define PROJECT 0x800F5888u
#define DRAW_PICTURE 0x80015EE8u
#define OPEN_PICTURE 0x80015704u
#define A_FILE_LBA 0x8005E430u
#define PICTURES_AT 0x3C19000u
#define STONE_ITEM 58u

/* RAM nothing reads: the instructions of the executable's 8001C37C (3.7 KB of them), which run from the
 * recompiled code. What looks free elsewhere (8009CBF8-8009E5F8) is each area's. */
#define S 0x8001C400u               /* what is kept, 60 bytes of it on the card, and OURS after them */
#define S_FLOOR (S + 0)
#define S_BUILT (S + 2)             /* 1 + the floor the squares are for, 0 none */
#define S_GODDESS (S + 4)           /* the nine found, a bit each */
#define S_KAPPA (S + 6)
#define S_FOUND (S + 8)             /* 1 the Teleport Stone */
#define S_TODAY (S + 10)            /* 1 + the day it was last */
#define S_PROGRESS (S + 12)         /* 6 halfwords: how far each tool's curse is gone */
#define S_CARTER (S + 24)           /* 1 + the day of his last prayer */
#define S_FORGED (S + 26)           /* the tool at Saibara's: its number, +2, how many */
#define S_FORGE_DAY (S + 32)        /* the day it is ready */
/* S + 34 to S + 48 are the others' (KEPT_... in psx_recomp.h), good with a mark at S + 50 */
#define S_OTHERS (S + 34)
#define S_OTHERS_MARK (S + 50)
#define OTHERS_MARK 0x2101u
#define S_KEPT 60u
#define S_OURS (S + 60)
#define CELLS 0x8001C440u           /* 100 bytes: 1 a rock, 2 one breaking, 16 a ladder below */
#define GIVEN 0x8001C4B0u           /* an item to give */
#define WORK 0x8001C4C0u
#define ENTRY 0x8001C4E0u           /* a door of ours, as the areas' (44 bytes) */
#define STONE_REC 0x8001C520u
#define STONE_DATA 0x8001C600u      /* 200 bytes */
#define CHEST_REC 0x8001CD00u        /* (the sprinklers' place: they are not in a mine) two of 48, then two of 200 */
#define CHEST_DATA 0x8001CD90u
#define CHEST_X 960
#define STONE_X 896                 /* VRAM nothing uses */
#define STONE_Y 160

#define CARD_MARK 0x31304E4Du       /* "MN01" */
#define FORGE_PRICE 50000
#define FORGE_DAYS 3
#define PRAYER_PRICE 1000
#define GOOD_SOUND 19
#define SAIBARA 4

enum { ROCK = 1, BREAKING = 2, CHEST = 3, OPENED = 4, LADDER = 16, PIT = 32 };
enum { SPRING, LAKE };
#define DEBUG_SHOWN (1u << 30)
static int h16(uint32_t at) { return (int16_t)MEM_R16(at); }
static int mine_kind(void) { int k = h16(KIND); return k == 67 ? SPRING : k == 55 && h16(KIND + 2) != 66 ? LAKE : -1; }
static int today(void) { return h16(DATE) * 120 + h16(DATE + 2) * 30 + h16(DATE + 4); }
static uint32_t roll(uint32_t n) { return between_call(&g_cpu, RANDOM, n, 0) % n; }
static void sound(uint32_t n) { between_call(&g_cpu, PLAY_SOUND, n, 0); }
int mine_on(void) { return g_cfg.bigmine && !g_view2_run && mine_kind() >= 0; }
int mine_floor(void) { return mine_on() ? h16(S_FLOOR) : -1; }

static void say(const char *s) {
    LOGI("%s", s);
#ifdef __3DS__
    ui_said(s);
#endif
}

void mine_says(const char *s) { say(s); }

/* ------------------------------------------------------------------ testing (debugmode) */
static uint32_t cheat;              /* DEBUG_... */
int mine_sure(void) { return g_cfg.debugmode && cheat & DEBUG_SURE; }
static int lucky(void) { return g_cfg.debugmode && cheat & DEBUG_LUCKY; }
static int free_of_rules(void) { return g_cfg.debugmode && cheat & DEBUG_FREE; }
int mine_free_of_rules(void) { return free_of_rules(); }
uint32_t debug_flags(void) { return g_cfg.debugmode ? cheat : 0; }

/* ------------------------------------------------------------------ a floor */
/* A wider one (minewide.c) has its squares, 20 a column, and what was dug in them in a place of its own; the game's own
 * 10 x 10 are not used then */
static int is_wide(void) { return g_cfg.minewide && mine_is_wide(h16(S_FLOOR) + 1); }
static int cols(void) { return is_wide() ? (int)MEM_R16(MINE_WIDE + 4) : 10; }
static int rows(void) { return is_wide() ? (int)MEM_R16(MINE_WIDE + 6) : 10; }
static __attribute__((noinline)) uint32_t cell(int x, int y) { return is_wide() ? MINE_WIDE + 16 + (uint32_t)(x * 20 + y) : CELLS + (uint32_t)(x * 10 + y); }
static uint32_t dug_at(int x, int y) { return is_wide() ? MINE_WIDE + 416 + (uint32_t)(x * 20 + y) : SQUARES(h16(MINE), x, y); }     /* 1 dug, 2 the ladder */
static int32_t find_square(int32_t x, int32_t z, int *col, int *row) {
    if (x < -2000 || z > 2000) return 0;
    *col = (x + 2000) / 400;
    *row = (2000 - z) / 400;
    return *col < cols() && *row < rows();
}
/* how wide a floor is: one in five a hall, one in three somewhat wider */
static void size_of(int floor, int *w, int *h) {
    static const uint8_t HALL[4][2] = { { 18, 14 }, { 14, 16 }, { 20, 12 }, { 16, 14 } }, ROOM[3][2] = { { 14, 12 }, { 12, 14 }, { 16, 10 } };
    *w = *h = 10;
    if (!g_cfg.minewide || floor <= 0) return;
    if (floor % 5 == 0) { *w = HALL[floor / 5 % 4][0]; *h = HALL[floor / 5 % 4][1]; }
    else if (floor % 3 == 0) { *w = ROOM[floor / 3 % 3][0]; *h = ROOM[floor / 3 % 3][1]; }
}
static int digs(int x, int y) { uint32_t p = MEM_R32(TILES + (uint32_t)(y * 45 + x) * 4); return p >> 21 == 0x80000000u >> 21 && MEM_R32(p) & 8; }

static void under_feet(int *col, int *row) {        /* the player's square, or the nearest */
    int32_t x = (int32_t)MEM_R32(PLAYER_POS), z = (int32_t)MEM_R32(PLAYER_POS + 8);
    *col = x < -2000 ? 0 : (x + 2000) / 400;
    *row = z > 2000 ? 0 : (2000 - z) / 400;
    if (*col >= cols()) *col = cols() - 1;
    if (*row >= rows()) *row = rows() - 1;
}

/* how many: more where the GBA's rooms are bigger */
static int rocks_of(int floor) { return !floor ? 20 : floor % 5 == 0 ? 55 : floor % 3 == 0 ? 40 : 30; }
/* in a wider one, as thick as the GBA's: 300 on 28 x 28 squares, 100 on 13 x 14 (its plain floors: 30 on 13 x 6) */
static int rocks_here(int floor) { int n = cols() * rows(); return !is_wide() ? rocks_of(floor) : floor % 5 == 0 ? n * 38 / 100 : n / 2; }
/* One in so many of its rocks has a jewel there; with fewer rocks each is likelier, so that a floor is as likely to have it */
static int as_likely(int of_256, int floor) {       /* of 10000 */
    double none = 1 - of_256 / 256.0, all = 1;
    int theirs = !floor ? 20 : floor % 5 == 0 ? 300 : floor % 3 == 0 ? 100 : 30, ours = rocks_here(floor), lo = 0, hi = 10000;
    for (int i = 0; i < theirs; i++) all *= none;
    while (lo < hi) {                               /* the least that leaves as few floors without */
        int mid = (lo + hi) / 2;
        double left = 1;
        for (int i = 0; i < ours; i++) left *= 1 - mid / 10000.0;
        if (left <= all) hi = mid; else lo = mid + 1;
    }
    return lo;
}

#define CHEST_FLOORS 20             /* one floor in so many has one */
/* a pitfall: one floor in so many of a hundred, where Friends of Mineral Town has them */
static int within(int f, const int16_t (*r)[2], int n) { for (int i = 0; i < n; i++) if (f >= r[i][0] && f <= r[i][1]) return 1; return 0; }
static int pit_odds(int f, int kind) {
    static const int16_t IN_SPRING[3][2] = { { 20, 93 }, { 101, 193 }, { 200, 248 } }, IN_LAKE[7][2] = { { 10, 68 }, { 80, 90 }, { 130, 140 }, { 150, 160 }, { 170, 180 }, { 200, 200 }, { 240, 248 } };
    if (kind == LAKE ? !within(f, IN_LAKE, 7) || (f < 69 && f % 10 == 9) : !within(f, IN_SPRING, 3)) return 0;
    return f < 100 ? 5 : f < 200 ? 10 : 15;
}
static void make_floor(void) {
    int floor = h16(S_FLOOR), kind = mine_kind(), px, py, ax = -9, ay = -9, n = 0, order[400], w = cols(), h = rows(), wide = is_wide();
    for (uint32_t i = 0; i < 100; i += 4) MEM_W32(CELLS + i, 0);
    for (int i = 0; i < w * h; i++) MEM_W8(cell(i / h, i % h), 0);
    under_feet(&px, &py);
    if (h16(MINE)) { ax = h16(MINE + 4); ay = h16(MINE + 6); }      /* the ladder up */
    for (int i = 0; i < w * h; i++) {
        int x = i / h, y = i % h;
        if (!digs(x, y) || (x >= px - 1 && x <= px + 1 && y >= py - 1 && y <= py + 1)) continue;
        if (x >= ax - 1 && x <= ax + 1 && y >= ay - 1 && y <= ay + 1) continue;
        order[n++] = i;
    }
    for (int i = n - 1; i > 0; i--) { int k = (int)roll((uint32_t)i + 1), t = order[i]; order[i] = order[k]; order[k] = t; }
    int rocks = rocks_here(floor), ladders = 0;
    const uint8_t *dig = kind == LAKE ? LAKE_DIG[LAKE_DIG_AT[floor]] : SPRING_DIG[SPRING_DIG_AT[floor]];
    for (int i = 0; i < n; i++) {
        int id = order[i], x = id / h, y = id % h;
        if (i < rocks && i < n - 8) { MEM_W8(cell(x, y), ROCK); continue; }
        if (floor < 255 && dig[0] && x > 0 && y > 0 && x < w - 1 && y < h - 1 && (roll(256) < dig[0] || (i == n - 1 && !ladders))) { MEM_W8(cell(x, y), LADDER); ladders++; }
    }
    if (floor < 255 && !ladders)                    /* (the last ones were all at the walls) */
        for (int i = n - 1; i >= 0 && !ladders; i--) {
            int id = order[i], x = id / h, y = id % h;
            if (x > 0 && y > 0 && x < w - 1 && y < h - 1) { MEM_W8(cell(x, y), LADDER); ladders++; }
        }
    if (g_cfg.minefinds && floor) {                 /* on squares with nothing: a chest, seldom, and a pitfall that is not seen */
        int chest = !roll((uint32_t)(CHEST_FLOORS * 100 / (w * h))) || lucky(), pit = (int)roll(100) < pit_odds(floor, kind) * (wide ? 2 : 1) || (pit_odds(floor, kind) && cheat & DEBUG_SURE && g_cfg.debugmode);
        for (int i = n - 1; i >= 0 && (chest || pit); i--) {
            int x = order[i] / h, y = order[i] % h;
            uint32_t at = cell(x, y);
            if (MEM_R8(at) || x < 1 || y < 1 || x > w - 2 || y > h - 2) continue;
            MEM_W8(at, chest ? CHEST : PIT);
            if (chest) chest = 0; else pit = 0;
        }
    }
    MEM_W16(S_BUILT, (uint16_t)(floor + 1));
    LOGI("mine: %s floor %d, %d rocks, %d ladders", kind == LAKE ? "lake" : "spring", floor, rocks < n - 8 ? rocks : n - 8, ladders);
}

/* entry of 80112D10: the mine is left (or the game starts): all of it forgotten */
void mine_reset(void) {
    if (g_view2_run) return;
    MEM_W16(S_FLOOR, 0);
    MEM_W16(S_BUILT, 0);
}

/* 801138FC: the ladder down is taken: the game's floor and its area were counted up */
void mine_down(void) {
    if (!mine_on()) return;
    int floor = h16(S_FLOOR) + 1;
    if (floor > 255) floor = 255;
    MEM_W16(S_FLOOR, (uint16_t)floor);
    MEM_W16(S_BUILT, 0);
    if (h16(MINE) > 1) {
        for (uint32_t i = 0; i < 100; i++) { MEM_W8(MINE + 22 + i, MEM_R8(MINE + 122 + i)); MEM_W8(MINE + 122 + i, 0); }
        MEM_W8(MINE + 12, 1);
        MEM_W8(MINE + 13, 0);
        MEM_W16(MINE, 1);
    }
    if (g_cfg.minewide) {                           /* the ladder up is where he went down, if that is in the next floor; its square is the game's to know */
        int w, h;
        size_of(floor, &w, &h);
        if (h16(MINE + 8) > w - 2) MEM_W16(MINE + 8, (uint16_t)(w - 2));
        if (h16(MINE + 10) > h - 2) MEM_W16(MINE + 10, (uint16_t)(h - 2));
        for (uint32_t i = 0; i < 100; i++) { MEM_W8(MINE + 22 + i, 0); MEM_W8(MINE + 122 + i, 0); }
        if (h16(MINE + 8) < 10 && h16(MINE + 10) < 10) MEM_W8(SQUARES(0, h16(MINE + 8), h16(MINE + 10)), 2);
    }
    int cols_then, rows_then, turn = (floor - 1) % 9;
    size_of(floor, &cols_then, &rows_then);
    if (turn == 8 && cols_then * rows_then > 100) turn = floor / 9 % 8;      /* (the lake's tenth is not cut as the others) */
    MEM_W32(AREA_WANTED, (mine_kind() == LAKE ? 234u : 245u) + 1u + (uint32_t)turn);
}

/* ------------------------------------------------------------------ the rocks' picture */
static void send(int x, int y, int w, int h, const uint16_t *v) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)y << 16 | (uint32_t)x);
    gpu_write_gp0((uint32_t)h << 16 | (uint32_t)w);
    for (int i = 0; i < w * h; i += 2) gpu_write_gp0(v[i] | (uint32_t)v[i + 1] << 16);
}
static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return rd16(p) | rd16(p + 2) << 16; }

static int stone_there;             /* its pictures are in VRAM (sent again with each area) */
/* The field's things in Spring are at the sector 28863 of A_FILE.BIN: 44 records, the stone's first (200 bytes: five
 * places in VRAM from +36, the whole one's, the colours', the broken ones'), then their pictures packed together;
 * the stone's five are one after another, the colours first, from +4E64. */
#define FIELD_SECTOR 28863u
#define STONE_PACK 0x4E64u
static void load_stone(void) {
    static uint8_t raw[2352], pack[4096];
    static uint16_t out[10 * 32];
    static const struct { uint8_t rect, w, h; uint16_t x, y; } to[5] = {
        { 1, 16, 1, STONE_X, STONE_Y + 36 }, { 0, 8, 24, STONE_X, STONE_Y }, { 2, 8, 26, STONE_X + 8, STONE_Y }, { 3, 10, 28, STONE_X + 16, STONE_Y }, { 4, 10, 31, STONE_X + 26, STONE_Y } };
    uint32_t lba = MEM_R32(A_FILE_LBA) + FIELD_SECTOR, p = STONE_PACK & 2047;
    stone_there = 0;
    for (uint32_t i = 0; i < 2; i++) {
        if (!cdrom_read_sector_raw(lba + (STONE_PACK >> 11) + i, raw)) return;
        memcpy(pack + i * 2048, raw + 24, 2048);
    }
    if (!cdrom_read_sector_raw(lba, raw)) return;
    uint8_t *rec = raw + 24;
    for (int i = 0; i < 5; i++) {
        uint32_t s = rd32(pack + p), fl = s >> 24, q = p + 12, w = rd16(pack + p + 8), h = rd16(pack + p + 10), total = w * 2 * h;
        uint8_t *o = (uint8_t *)out, v = 0;
        int run = 0, rep = 0;
        s &= 0xFFFFFFu;
        if (w != to[i].w || h != to[i].h || q + s > sizeof pack) { LOGE("mine: the stone's pictures are not there"); return; }
        for (uint32_t k = 0; k < total && q < sizeof pack; k++) {
            if (fl & 4) v = pack[q++];
            else {
                if (!run) { int c = pack[q++]; rep = c < 128; run = rep ? c : 256 - c; if (rep) v = pack[q++]; }
                if (!rep) v = pack[q++];
                run--;
            }
            o[fl & 8 ? k % h * w * 2 + k / h : k] = v;
        }
        send(to[i].x, to[i].y, (int)w, (int)h, out);
        uint8_t *r = rec + 36 + to[i].rect * 8;
        r[0] = (uint8_t)to[i].x; r[1] = (uint8_t)(to[i].x >> 8); r[2] = (uint8_t)to[i].y; r[3] = (uint8_t)(to[i].y >> 8);
        p += 12 + ((s + 3) & ~3u);
    }
    for (uint32_t i = 0; i < 200; i += 4) MEM_W32(STONE_DATA + i, rd32(rec + i));
    between_call(&g_cpu, OPEN_PICTURE, STONE_REC, STONE_DATA);
    own_picture(CHEST_REC, CHEST_DATA, CHEST_DOTS, CHEST_FOOT, CHEST_PAL, CHEST_X, 0, 64);
    own_picture(CHEST_REC + 48, CHEST_DATA + 200, CHEST_OPEN_DOTS, CHEST_FOOT, CHEST_PAL, CHEST_X, 32, 64);
    stone_there = 1;
}

/* the end of 80112FA8: the area's squares are there */
void mine_built(void) {
    if (!mine_on()) return;
    load_stone();
    if (!h16(MINE)) MEM_W16(S_FLOOR, 0);
    int w, h;
    size_of(h16(S_FLOOR), &w, &h);
    mine_widen(w, h, h16(S_FLOOR) + 1);
    if (h16(S_BUILT) != h16(S_FLOOR) + 1) make_floor();
}

/* (the area's own drawing, 800DC148) */
static uint32_t draw_call(CPU *c, uint32_t f, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t s4, uint32_t s5) {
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
#define BREAKS 12                   /* frames: 3 each of its four pictures (801213D8) */
static uint8_t breaking[400];       /* so many more frames */
void mine_draw(CPU *c) {
    if (!mine_on() || !stone_there || h16(S_BUILT) != h16(S_FLOOR) + 1) return;
    int w = cols(), h = rows(), px, py;
    under_feet(&px, &py);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        if (x < px - 9 || x > px + 9 || y < py - 9 || y > py + 9) continue;
        uint32_t at = cell(x, y), v = MEM_R8(at) & 15, picture = 0;
        if (!v) continue;
        if (v == BREAKING) {
            uint8_t *b = &breaking[x * 20 + y];
            if (!*b) { MEM_W8(at, MEM_R8(at) & 0xF0u); continue; }
            picture = (uint32_t)(BREAKS - *b) / 3;
            --*b;
        }
        uint32_t rec = v == CHEST ? CHEST_REC : v == OPENED ? CHEST_REC + 48 : STONE_REC;
        MEM_W16(WORK, (uint16_t)(x * 400 - 1800 + 150));                /* (where the field's are drawn in their squares) */
        MEM_W16(WORK + 2, (uint16_t)-100);
        MEM_W16(WORK + 4, (uint16_t)(1800 - y * 400 - 150));
        if (!draw_call(c, PROJECT, WORK, WORK + 8, 0, 0, 0, 0)) continue;
        uint32_t list = MEM_R32(MEM_R32(0x8005E3C0u) + 288u) + (MEM_R32(WORK + 16) >> 2 << 2);
        draw_call(c, DRAW_PICTURE, list, rec, v == BREAKING, picture, MEM_R16(WORK + 8), MEM_R16(WORK + 12));
    }
}

/* ------------------------------------------------------------------ in the way */
static int rock_at(int32_t x, int32_t z) {         /* all of its square, as the field's */
    int col, row;
    if (!find_square(x, z, &col, &row)) return 0;
    int v = MEM_R8(cell(col, row)) & 15;
    return v == ROCK || v == CHEST || v == OPENED;
}
/* entry of 800BE6E4 (does a point, a0's first word, hit something of the field?): 2 = it does */
int mine_solid(CPU *c) {
    if (!mine_on()) return 0;
    uint32_t q = c->r[4], pos = MEM_R32(q);
    if (!rock_at((int32_t)MEM_R32(pos), (int32_t)MEM_R32(pos + 8))) return 0;
    if (rock_at((int32_t)MEM_R32(PLAYER_POS), (int32_t)MEM_R32(PLAYER_POS + 8))) return 0;     /* (in one: may walk out) */
    MEM_W32(MEM_R32(q + 16), MEM_R32(q + 24) | 0x4000u);
    c->r[2] = 2;
    return 1;
}

/* ------------------------------------------------------------------ the hoe */
static int front(int *col, int *row, int far) {
    static const int8_t dx[4] = { 0, -1, 0, 1 }, dz[4] = { -1, 0, 1, 0 };
    uint32_t d = MEM_R16(FACING) & 3;
    return find_square((int32_t)MEM_R32(PLAYER_POS) + dx[d] * far, (int32_t)MEM_R32(PLAYER_POS + 8) + dz[d] * far, col, row);
}
static int dug_x, dug_y;
/* entry of 80113310: 1 = a rock is there, nothing dug (the swing has the hoe's own sound) */
int mine_no_dig(void) {
    int x, y;
    if (!mine_on() || !front(&x, &y, 400)) return 0;
    int v = MEM_R8(cell(x, y)) & 15;
    return v == ROCK || v == CHEST || v == OPENED;
}
/* 801133CC (t0 = x, a1 = y): 1 = ours, at the walls and by the ladder up too */
int mine_dig_at(CPU *c) {
    if (!mine_on()) return 0;
    int x = (int16_t)c->r[8], y = (int16_t)c->r[5], cx = h16(MINE + 4);
    dug_x = x;
    dug_y = y;
    if (x <= 0 || y <= 0 || x >= 9 || y >= 9 || (h16(MINE) > 0 && x >= cx - 2 && x <= cx + 2)) {
        c->r[8] = cx <= 4 ? 8 : 1;                  /* (as minedig: what is only compared) */
        if (y <= 0 || y >= 9) c->r[5] = 1;
    }
    return 1;
}
/* 8011353C: is the way down here? */
uint32_t mine_ladder_here(uint32_t roll_says) {
    if (!mine_on()) return roll_says;
    return (MEM_R8(cell(dug_x, dug_y)) & LADDER) != 0;
}

/* ------------------------------------------------------------------ the game's own on a wider floor */
/* entry of 801136D0 (a0 a point; *a1, *a2 its square; 0 good, 1 no ground to dig, 2 before the first, 3 past the last) */
int mine_which_square(CPU *c) {
    if (!mine_on() || !is_wide()) return 0;
    int x = (int32_t)MEM_R32(c->r[4]) + 2000, z = 2000 - (int32_t)MEM_R32(c->r[4] + 8);
    x = x < 0 ? -1 : x / 400;
    z = z < 0 ? -1 : z / 400;
    MEM_W16(c->r[5], (uint16_t)x);
    MEM_W16(c->r[6], (uint16_t)z);
    c->r[2] = x < 0 || z < 0 ? 2 : x >= cols() || z >= rows() ? 3 : !digs(x, z);
    return 1;
}
/* entry of 80112EC4 (a0 1 down, 0 up; a1 the floor it is on or the one above; a2, a3 the square he is on): is the ladder
 * there? then a square of the game's says so; 1 = it is not */
int mine_ladder_asked(CPU *c) {
    if (!mine_on() || !is_wide()) return 0;
    int x = (int16_t)c->r[6], y = (int16_t)c->r[7];
    c->r[2] = 0;
    if (c->r[4] ? MEM_R8(dug_at(x, y)) != 2 : x != h16(MINE + 4) || y != h16(MINE + 6)) return 1;
    if (c->r[4]) { MEM_W16(MINE + 8, (uint16_t)x); MEM_W16(MINE + 10, (uint16_t)y); }
    c->r[6] = c->r[7] = 0;
    MEM_W8(SQUARES(c->r[5], 0, 0), 2);
    return 0;
}
static void repaint(int x, int y, int as) { draw_call(&g_cpu, 0x80113208u, (uint32_t)x, (uint32_t)y, (uint32_t)as, 0, 0, 0); }
/* entry of 80113124: what was dug is drawn again */
int mine_repaint(void) {
    if (!mine_on() || !is_wide()) return 0;
    for (int x = 0; x < cols(); x++) for (int y = 0; y < rows(); y++) { int v = MEM_R8(dug_at(x, y)); if (v) repaint(x, y, v); }
    return 1;
}
/* entry of 80113310, after mine_no_dig: the hoe; v0 1 = something was found */
int mine_wide_dig(CPU *c) {
    if (!mine_on() || !is_wide()) return 0;
    int x, y;
    c->r[2] = 0;
    if (!front(&x, &y, 400) || !digs(x, y) || MEM_R8(dug_at(x, y)) || (x == h16(MINE + 4) && y == h16(MINE + 6))) return 1;
    dug_x = x;
    dug_y = y;
    if (MEM_R8(cell(x, y)) & LADDER && !MEM_R8(MINE + 12 + (uint32_t)h16(MINE))) {
        MEM_W8(dug_at(x, y), 2);
        MEM_W8(MINE + 12 + (uint32_t)h16(MINE), 1);
        MEM_W16(MINE + 8, (uint16_t)x);
        MEM_W16(MINE + 10, (uint16_t)y);
        repaint(x, y, 2);
        return 1;
    }
    MEM_W8(dug_at(x, y), 1);
    repaint(x, y, 1);
    uint32_t regs[32];
    memcpy(regs, c->r, sizeof regs);
    mine_dig_item(c);
    uint32_t id = c->r[2] & 0xFFFFu;
    memcpy(c->r, regs, sizeof regs);
    if (!id) return 1;
    MEM_W16(GIVEN, (uint16_t)id);
    MEM_W16(GIVEN + 2, 0);
    MEM_W16(GIVEN + 4, 1);
    between_call(&g_cpu, GIVE_ITEM, GIVEN, 0);
    c->r[2] = 1;
    return 1;
}

static int flag(uint32_t n) { return (int)between_call(&g_cpu, FLAG_GET, n, 0) == 1; }
static int curse_here(int floor) {                  /* the tool cursed on this floor of the lake's, -1 none */
    static const uint8_t at[6][2] = { { 79, 0 }, { 39, 1 }, { 49, 2 }, { 59, 3 }, { 69, 4 }, { 29, 5 } };
    for (int i = 0; i < 6; i++) if (at[i][0] == floor) return at[i][1];
    return -1;
}

/* where there would be nothing (about two digs in three; minefinds): the two great finds, deeper more often, and junk, or
 * now and then a piece of ore or a stone after all */
static uint32_t more_to_find(int floor, int lake) {
    static const uint16_t junk[5] = { 233, 235, 236, 62, 58 };
    int r = (int)roll(1000), most = 1 + floor / 80, fossil = 2 + floor / 50;
    if (r < most) return NEW_ITEM + ITEM_PIRATE_TREASURE;
    if ((r -= most) < fossil) return NEW_ITEM + ITEM_FISH_FOSSIL;
    if ((r -= fossil) < 110) return junk[roll(5)];
    if ((r -= 110) < 50) return lake ? NEW_ITEM + (roll(3) ? ITEM_AMETHYST : ITEM_FLUORITE) : floor < 60 || roll(3) ? 124 : 123;
    return 0;
}

/* entry of 80113A20: what the hoe brings up (v0; 0 nothing) */
int mine_dig_item(CPU *c) {
    if (!mine_on()) return 0;
    int floor = h16(S_FLOOR), lake = mine_kind() == LAKE, tool = lake ? curse_here(floor) : -1;
    const uint8_t *odds = lake ? LAKE_DIG[LAKE_DIG_AT[floor]] : SPRING_DIG[SPRING_DIG_AT[floor]];
    uint32_t v = 0;
    int r = (int)roll(256u - odds[0]);
    if (tool >= 0 && (lucky() || r < odds[4])) { if (curse_find(tool, free_of_rules())) goto done; }
    if (lake && floor == 8 && !flag(96) && roll(100) < 50) { between_call(&g_cpu, FLAG_SET, 96, 1); v = 99; goto done; }     /* the Ketchup recipe */
    r -= odds[4];
    if (r < 0) goto done;
    if (r < odds[3] || (lucky() && odds[3])) {      /* the Power Berry: once */
        uint32_t f = lake ? 98 : 97;
        if (!flag(f)) { between_call(&g_cpu, FLAG_SET, f, 1); v = 103; goto done; }
    }
    r -= odds[3];
    if (r < 0) goto done;
    if (r < odds[1]) { MEM_W16(COINS, (uint16_t)(5 + roll(16))); v = 102; goto done; }
    r -= odds[1];
    if (r < odds[2]) v = NEW_ITEM + ITEM_BLACK_GRASS;
    else if (g_cfg.minefinds) v = more_to_find(floor, lake);
    if (MEM_R8(cell(dug_x, dug_y)) & PIT) { MEM_W8(cell(dug_x, dug_y), MEM_R8(cell(dug_x, dug_y)) & ~(uint32_t)PIT); say("A pitfall! It is filled in now."); }
done:
    c->r[2] = v;
    return 1;
}
uint32_t mine_item_known(uint32_t known, uint32_t id) { return item_is_new((int16_t)id) ? 1u : known; }      /* 80113650 */

/* ------------------------------------------------------------------ the hammer */
static const uint8_t GODDESS_FLOOR[9] = { 60, 102, 123, 152, 155, 171, 190, 202, 222 };
static const uint8_t KAPPA_FLOOR[9] = { 0, 40, 60, 80, 120, 140, 160, 180, 255 };
#define JEWEL_OF(lake, floor) ((lake) ? (floor) == 255 ? 50 : (floor) >= 120 ? 2 : 1 : 10)     /* of 256 a rock, in the GBA's */

#define MYTHIC_ODDS 3               /* of 256 a rock, on the Goddess Jewels' floors once the six tools are blessed (1 in the GBA's, with three times the rocks) */
static uint32_t rock_item(void) {
    static const uint16_t spring[7] = { 312, 124, 123, 122, 96, 97, 98 };
    static const uint16_t lake[13] = { 312, NEW_ITEM + ITEM_AMETHYST, NEW_ITEM + ITEM_AGATE, NEW_ITEM + ITEM_FLUORITE, NEW_ITEM + ITEM_PERIDOT, NEW_ITEM + ITEM_TOPAZ,
        NEW_ITEM + ITEM_RUBY, NEW_ITEM + ITEM_EMERALD, NEW_ITEM + ITEM_DIAMOND, NEW_ITEM + ITEM_MOON_STONE, NEW_ITEM + ITEM_SAND_ROSE, NEW_ITEM + ITEM_PINK_DIAMOND,
        NEW_ITEM + ITEM_ALEXANDRITE };
    int floor = h16(S_FLOOR), is_lake = mine_kind() == LAKE;
    uint32_t found = is_lake ? S_KAPPA : S_GODDESS;
    for (int i = 0; i < 9; i++) {
        if ((is_lake ? KAPPA_FLOOR : GODDESS_FLOOR)[i] != floor || MEM_R16(found) >> i & 1) continue;
        if (!lucky() && (int)roll(10000) >= as_likely(JEWEL_OF(is_lake, floor), floor)) continue;
        MEM_W16(found, (uint16_t)(MEM_R16(found) | 1u << i));
        return NEW_ITEM + (is_lake ? ITEM_KAPPA_JEWEL : ITEM_GODDESS_JEWEL);
    }
    int r = (int)roll(256);
    if (is_lake) {
        const uint8_t *odds = LAKE_ROCK[LAKE_ROCK_AT[floor]];
        for (int i = 0; i < 13; i++) { if (r < odds[i]) return lake[i]; r -= odds[i]; }
        return 0;
    }
    const uint8_t *odds = SPRING_ROCK[SPRING_ROCK_AT[floor]];
    if (odds[9] && !(MEM_R16(S_FOUND) & 1) && (h16(DATE) >= 2 || free_of_rules()) && (lucky() || roll(256) < odds[9])) {
        MEM_W16(S_FOUND, MEM_R16(S_FOUND) | 1u);
        return NEW_ITEM + ITEM_TELEPORT_STONE;
    }
    if (curse_all_blessed() || free_of_rules())
        for (int i = 0; i < 9; i++) if (GODDESS_FLOOR[i] == floor && (lucky() || roll(256) < MYTHIC_ODDS)) return NEW_ITEM + ITEM_MYTHIC_STONE;
    for (int i = 0; i < 7; i++) { if (r < odds[i]) return spring[i]; r -= odds[i]; }
    return 0;
}

static int hammer_gave;
/* entry of 800C541C (a0 the player): the hammer falls: 1 = in the mine, nothing else to do */
int mine_hammer(CPU *c) {
    (void)c;
    hammer_gave = 0;
    if (!mine_on()) return 0;
    int x, y;
    if (!front(&x, &y, 400) || (MEM_R8(cell(x, y)) & 15) != ROCK) return 1;
    MEM_W8(cell(x, y), (MEM_R8(cell(x, y)) & 0xF0u) | BREAKING);
    breaking[x * 20 + y] = BREAKS;
    uint32_t id = rock_item();
    if (!id) return 1;
    MEM_W16(GIVEN, (uint16_t)id);
    MEM_W16(GIVEN + 2, 0);
    MEM_W16(GIVEN + 4, 1);
    between_call(&g_cpu, GIVE_ITEM, GIVEN, 0);
    hammer_gave = 1;
    return 1;
}
uint32_t mine_hammer_gave(uint32_t v) { if (!hammer_gave) return v; hammer_gave = 0; return 1; }        /* 800C6604 */

/* ------------------------------------------------------------------ the rucksack */
static uint32_t places(void) { int l = h16(BAG_LEVEL); return 2u << (l < 0 ? 0 : l > 2 ? 2 : l); }
static int many(uint32_t at) { int n = h16(at + 4); return n < 1 ? 1 : n; }
int bag_count(int id) {
    int n = h16(ITEM_HAND) == id;
    for (uint32_t i = 0; i < places(); i++) if (h16(BAG_ITEMS + i * 6) == id) n += many(BAG_ITEMS + i * 6);
    return n;
}
static void bag_drop(uint32_t at) { MEM_W16(at, 0); MEM_W16(at + 2, 0); MEM_W16(at + 4, 0); }
static void bag_take(int id, int n) {               /* (not what is in the hands) */
    for (uint32_t i = 0; i < places() && n > 0; i++) {
        uint32_t at = BAG_ITEMS + i * 6;
        if (h16(at) != id) continue;
        int k = many(at) < n ? many(at) : n;
        n -= k;
        if (many(at) == k) { between_call(&g_cpu, DROP_PICTURE, (uint32_t)id, 0); bag_drop(at); }
        else MEM_W16(at + 4, (uint16_t)(many(at) - k));
    }
}
static int put_in(uint32_t at, uint32_t n, int id, int count) {
    int most = g_cfg.bagstack ? 9 : 1;
    for (uint32_t i = 0; i < n; i++)
        if (h16(at + i * 6) == id && many(at + i * 6) + count <= most) { MEM_W16(at + i * 6 + 4, (uint16_t)(many(at + i * 6) + count)); return 1; }
    for (uint32_t i = 0; i < n; i++)
        if (!MEM_R16(at + i * 6)) { MEM_W16(at + i * 6, (uint16_t)id); MEM_W16(at + i * 6 + 2, 0); MEM_W16(at + i * 6 + 4, (uint16_t)count); return 1; }
    return 0;
}
/* debugmode: a thing where the game keeps it (its record's flags: food in the fridge), so many of it; what of the food
 * went to the cabinet before comes over */
#define THE_FRIDGE 0x80070D42u
static int is_food(int id) { return (MEM_R32(0x8004B1A4u + (uint32_t)id * 40u + 24) >> 28 & 7) == 4; }
static int stored_at(uint32_t home, int id, int count) {
    for (uint32_t i = 0; i < 64; i++) if (h16(home + i * 6) == id) { if (many(home + i * 6) < count) MEM_W16(home + i * 6 + 4, (uint16_t)count); return 1; }
    for (uint32_t i = 0; i < 64; i++) if (!MEM_R16(home + i * 6)) {
        MEM_W16(home + i * 6, (uint16_t)id); MEM_W16(home + i * 6 + 2, 0); MEM_W16(home + i * 6 + 4, (uint16_t)count); return 1; }
    return 0;
}
static int stored(int id, int count) { return stored_at(is_food(id) ? THE_FRIDGE : CABINET, id, count); }
static void food_home(void) {
    for (uint32_t i = 0; i < 64; i++) {
        uint32_t at = CABINET + i * 6;
        if (!MEM_R16(at) || !is_food(h16(at)) || !stored(h16(at), many(at) > 9 ? 9 : many(at))) continue;
        for (uint32_t k = 0; k < 6; k += 2) MEM_W16(at + k, 0);
    }
}
static int give_bag(int id, int count) {            /* the rucksack, else the cabinet */
    if (put_in(BAG_ITEMS, places(), id, count)) {
        between_call(&g_cpu, LOAD_PICTURE, (uint32_t)id, 0);
        return 1;
    }
    return put_in(CABINET, 64, id, count) ? 2 : 0;
}

/* The gems and the Teleport Stone are tools: in the rucksack's tools, else in the toolbox */
static int a_tool(int id) { id -= (int)NEW_ITEM; return id == ITEM_TELEPORT_STONE || id == ITEM_GODDESS_GEM || id == ITEM_KAPPA_GEM || id == ITEM_MYSTRILE_BELL; }
static int tool_at(int id) {                        /* 1 in the hand, 2 in the rucksack, 3 in the box */
    if (h16(TOOL_HAND) == id) return 1;
    for (uint32_t i = 0; i < 8; i++) if (h16(BAG_TOOLS + i * 6) == id) return 2;
    for (uint32_t i = 0; i < 64; i++) if (h16(TOOLBOX + i * 6) == id) return 3;
    return 0;
}
static int give_tool(int id) {
    for (uint32_t i = 0; i < places() + 64; i++) {
        uint32_t at = i < places() ? BAG_TOOLS + i * 6 : TOOLBOX + (i - places()) * 6;
        if (MEM_R16(at)) continue;
        MEM_W16(at, (uint16_t)id);
        MEM_W16(at + 2, 0);
        MEM_W16(at + 4, 1);
        if (i < places()) between_call(&g_cpu, LOAD_PICTURE, (uint32_t)id, 0);
        return 1;
    }
    return 0;
}
/* a bag of seeds: with those of its kind, if he has some (crops.c) */
int mine_give_tool(int id) {
    for (uint32_t i = 0; i < 1 + places() + 64; i++) {
        uint32_t at = !i ? TOOL_HAND : i <= places() ? BAG_TOOLS + (i - 1) * 6 : TOOLBOX + (i - 1 - places()) * 6;
        if (h16(at) == id && h16(at + 4) < 99) { MEM_W16(at + 4, (uint16_t)(h16(at + 4) + 1)); return 1; }
    }
    return give_tool(id);
}
static int give_kept(int id, int n) { return a_tool(id) ? give_tool(id) : give_bag(id, n); }

/* one among the things (just found, or from before they were tools) goes to the tools */
static void sort_tools(void) {
    for (uint32_t i = 0; i < places(); i++) {
        uint32_t at = BAG_ITEMS + i * 6;
        int id = h16(at);
        if (!a_tool(id)) continue;
        between_call(&g_cpu, DROP_PICTURE, (uint32_t)id, 0);
        bag_drop(at);
        if (!give_tool(id)) { MEM_W16(at, (uint16_t)id); MEM_W16(at + 4, 1); between_call(&g_cpu, LOAD_PICTURE, (uint32_t)id, 0); return; }
        say(id == (int)NEW_ITEM + ITEM_MYSTRILE_BELL ? "The bell is with your tools now." : id == (int)NEW_ITEM + ITEM_TELEPORT_STONE ? "The Teleport Stone is with your tools now." : "The gem is with your tools now.");
    }
}

/* nine jewels become the gem */
static void merge_jewels(void) {
    static const struct { int jewel, gem; const char *said; } m[2] = {
        { (int)NEW_ITEM + ITEM_GODDESS_JEWEL, (int)NEW_ITEM + ITEM_GODDESS_GEM, "The nine Goddess Jewels became a Goddess Gem!" },
        { (int)NEW_ITEM + ITEM_KAPPA_JEWEL, (int)NEW_ITEM + ITEM_KAPPA_GEM, "The nine Kappa Jewels became a Kappa Gem!" } };
    for (int i = 0; i < 2; i++) {
        int hand = h16(ITEM_HAND) == m[i].jewel;
        if (bag_count(m[i].jewel) - hand < 9) continue;
        bag_take(m[i].jewel, 9);
        give_tool(m[i].gem);
        sound(GOOD_SOUND);
        say(m[i].said);
    }
}

int mine_tool_there(int id) { return tool_at(id); }
static int equipped(int item) {                     /* the tool in the hands, or on the X button (and carried) */
    if (!g_cfg.bigmine) return 0;
    int id = (int)NEW_ITEM + item, at = tool_at(id);
    if (at == 1) return 1;
#ifdef __3DS__
    return at == 2 && ui_item_x() == id;
#else
    return 0;
#endif
}
int teleport_ready(void) { return !g_view2_run && (equipped(ITEM_TELEPORT_STONE) || (g_cfg.debugmode && cheat & DEBUG_TELEPORT)); }

/* The gems: 1 stamina a minute of the clock outside (half a second), 1 tiredness every five of these. By the time played, not by the game's
 * clock, which stands still in the mines and the houses; at the pace it has outside. Not while someone
 * speaks or the place changes */
#define GEM_FRAMES 30
static void gems(void) {
    static int was, some, five;
    int now = (int)frame_count(), n = now - was;
    was = now;
    if (n <= 0 || n > 30 || MEM_R32(MENU_FLAGS) & 0x08000000u || MEM_R32(AREA_STEP)) return;
    some += n;
    n = some / GEM_FRAMES;
    some %= GEM_FRAMES;
    if (!n) return;
    if (equipped(ITEM_GODDESS_GEM)) {
        int left = h16(STAMINA) + n, most = h16(STAMINA_MOST);
        MEM_W16(STAMINA, (uint16_t)(left > most ? most > h16(STAMINA) ? most : h16(STAMINA) : left));
    }
    if (equipped(ITEM_KAPPA_GEM)) {
        five += n;
        int tired = h16(TIRED) - five / 5;
        five %= 5;
        MEM_W16(TIRED, (uint16_t)(tired < 0 ? 0 : tired));
    }
}

/* The things there is only one of are not lost: thrown away (800CBF70, a1 the item) they come back */
static int lost;
static int only_one(int id) {
    id -= (int)NEW_ITEM;
    return id == ITEM_TELEPORT_STONE || id == ITEM_GODDESS_GEM || id == ITEM_KAPPA_GEM || id == ITEM_GODDESS_JEWEL || id == ITEM_KAPPA_JEWEL;
}
void mine_thrown(uint32_t item) { if (!g_view2_run && only_one((int16_t)MEM_R16(item))) lost = (int16_t)MEM_R16(item); }

/* ------------------------------------------------------------------ the curses, broken as in the GBA's */
enum { SICKLE, HOE, AXE, HAMMER, CAN, ROD };
static const uint8_t LIMIT[6] = { 10, 10, 255, 10, 10, 255 };
static void progress(int tool, int n) {
    uint32_t at = S_PROGRESS + (uint32_t)tool * 2;
    int v = h16(at) + n;
    MEM_W16(at, (uint16_t)v);
    if (v < LIMIT[tool]) return;
    MEM_W16(at, 0);
    curse_set(tool, BLESSED);
    sound(GOOD_SOUND);
    say("The curse is broken! The tool is blessed.");
}
/* a cursed tool was used (its stamina is asked for) */
void mine_tool_used(int tool) { if (g_cfg.bigmine && !g_view2_run && (tool == AXE || tool == ROD)) progress(tool, 1); }

static void ours(void) {                             /* still instructions there: nothing yet */
    if (MEM_R16(S_OTHERS_MARK) != OTHERS_MARK && MEM_R32(S_OURS) == CARD_MARK) for (uint32_t i = S_OTHERS; i <= S_OTHERS_MARK; i += 2) MEM_W16(i, i == S_OTHERS_MARK ? OTHERS_MARK : 0);
    if (MEM_R32(S_OURS) == CARD_MARK) return;
    for (uint32_t i = 0; i < S_KEPT; i += 4) MEM_W32(S + i, 0);
    MEM_W32(S_OURS, CARD_MARK);
}
static void new_day(void) {
    int day = today() + 1, was = h16(S_TODAY);
    if (day == was) return;
    if (day < was) {                                /* another game (a diary brings its own) */
        for (uint32_t i = 0; i < S_KEPT; i += 4) MEM_W32(S + i, 0);
        MEM_W32(HORSE_BOX + 52, 0);
        horse_box_ours();
        was = 0;
    }
    MEM_W16(S_TODAY, (uint16_t)day);
    if (!was || !g_cfg.bigmine) return;
    static const int8_t days[2] = { SICKLE, HAMMER };
    for (int i = 0; i < 2; i++) {
        if (curse_state(days[i]) != CURSED) continue;
        if (curse_in_hand() == CURSED && curse_tool(h16(TOOL_HAND)) == days[i]) progress(days[i], 1);
        else MEM_W16(S_PROGRESS + (uint32_t)days[i] * 2, 0);
    }
}

/* Carter, with a cursed tool in the hands: what he says (800C88F0 / 800C9050, then the text) */
const char *mine_carter(int tool) {
    static char t[120];
    int n = h16(S_PROGRESS + (uint32_t)tool * 2);
    if (free_of_rules()) {
        curse_set(tool, BLESSED);
        MEM_W16(S_PROGRESS + (uint32_t)tool * 2, 0);
        return "Let us pray...\nThere! It is blessed now.";
    }
    if (tool == HOE || tool == CAN) {
        if (h16(S_CARTER) == today() + 1) return "We prayed for it today.\nPlease come again another\nday.";
        if ((int32_t)MEM_R32(MONEY) < PRAYER_PRICE) return "I can pray for that tool, for\nan offering of 1000G.";
        MEM_W32(MONEY, MEM_R32(MONEY) - PRAYER_PRICE);
        MEM_W16(S_CARTER, (uint16_t)(today() + 1));
        progress(tool, 1);
        if (n + 1 >= LIMIT[tool]) return "Let us pray...\nThere! The curse is gone.\nIt is blessed now.";
        snprintf(t, sizeof t, "Let us pray for that tool.\nThe curse gets weaker.\n%d of %d prayers.", n + 1, LIMIT[tool]);
        return t;
    }
    if (tool == AXE || tool == ROD) snprintf(t, sizeof t, "That curse wears off as you\nuse the tool.\n%d of 255 times.", n);
    else snprintf(t, sizeof t, "That curse breaks if you\nkeep the tool 10 days.\n%d of 10 days.", n);
    return t;
}

/* ------------------------------------------------------------------ Saibara's forge */
/* As the game's own works of his: talked to with the ore in hand, his script (commands of 16 bytes, run at 800E40CC)
 * asks whether to level a tool up or to give the ore (it compares the item, its variable 11, with 124, 123, 122 and
 * 96), and the first answer opens his shop (command 81: 8, 4), which looks at the tool in hand and says so. The
 * Mythic Stone counts as 96 in that question, and what the shop says is written over. */
static const char *const TOOL_NAME[6] = { "Sickle", "Hoe", "Ax", "Hammer", "Watering Can", "Fishing Rod" };
enum { NOTHING, ASKED, SHOWN, WAITING, READY, NO_ROOM, NO_MONEY, NOT_BLESSED, TAKEN, LEFT };
static int forge, forging;
#define STONE ((int)NEW_ITEM + ITEM_MYTHIC_STONE)
#define PUT_DOWN 0x800CB4E0u
#define ITEM_GONE 0x800D7328u

uint32_t forge_script(uint32_t yes, uint32_t at) {
    int op = MEM_R8(at), a0 = h16(at + 4), a3 = (int)MEM_R32(at + 12);
    if (!g_cfg.bigmine || g_view2_run) return yes;
    if (op == 35 || op == 37) { forging = 0; return yes; }              /* a talk's first, its last */
    if (op != 15 || h16(ITEM_HAND) != STONE) return yes;
    if (a0 == 11 && a3 == 96) { forging = 1; return 1; }
    if (a0 == 1 && a3 == 1 && forging && yes) {
        forging = 0;
        forge = MEM_R16(S_FORGED) ? WAITING : curse_in_hand() != BLESSED ? NOT_BLESSED : (int32_t)MEM_R32(MONEY) < FORGE_PRICE ? NO_MONEY : ASKED;
    }
    return yes;
}

void forge_talk_start(uint32_t villager, uint32_t player) {
    forge = NOTHING;
    if (g_view2_run || MEM_R16(villager) != SAIBARA || MEM_R16(player + 0x8A) || !MEM_R16(S_FORGED)) return;
    if (today() < h16(S_FORGE_DAY) && !free_of_rules()) { forge = WAITING; return; }
    forge = put_in(BAG_TOOLS, places(), h16(S_FORGED), 1) || put_in(TOOLBOX, 64, h16(S_FORGED), 1) ? READY : NO_ROOM;
    if (forge == NO_ROOM) return;
    for (uint32_t i = 0; i < 64 + places(); i++) {              /* (its level and its water) */
        uint32_t at = i < places() ? BAG_TOOLS + i * 6 : TOOLBOX + (i - places()) * 6;
        if (MEM_R16(at) != MEM_R16(S_FORGED)) continue;
        MEM_W16(at + 2, MEM_R16(S_FORGED + 2));
        MEM_W16(at + 4, MEM_R16(S_FORGED + 4));
        if (i < places()) between_call(&g_cpu, LOAD_PICTURE, MEM_R16(at), 0);
        break;
    }
    curse_set(curse_tool(h16(S_FORGED)), MYTHIC);
}
void forge_text_loaded(void) {
    char t[160];
    if (g_view2_run) return;
    if (forge == SHOWN) forge = NOTHING;            /* another text: the question was left */
    if (forge == NOTHING) return;
    const char *tool = TOOL_NAME[curse_tool(h16(forge == READY || forge == NO_ROOM || forge == WAITING || forge == TAKEN ? S_FORGED : TOOL_HAND)) % 6];
    int days = h16(S_FORGE_DAY) - today();
    switch (forge) {
    case ASKED: snprintf(t, sizeof t, "A Mythic Stone! Forge the\n%s for 50000G?| Yes, please.\n No, thank you.", tool); break;
    case WAITING: snprintf(t, sizeof t, "Your %s is not\nready. Come back in\n%d %s.", tool, days, days == 1 ? "day" : "days"); break;
    case READY: snprintf(t, sizeof t, "It is done, the best work of\nmy life: the Mythic\n%s!", tool); break;
    case NO_ROOM: snprintf(t, sizeof t, "Your %s is ready,\nbut you have no room\nfor it.", tool); break;
    case NOT_BLESSED: snprintf(t, sizeof t, "A Mythic Stone! It only takes\nto a blessed tool. Equip one\nand come back."); break;
    case TAKEN: snprintf(t, sizeof t, "Leave the %s\nto me. Come back in\n3 days.", tool); break;
    case LEFT: snprintf(t, sizeof t, "Come back when you change\nyour mind."); break;
    default: snprintf(t, sizeof t, "A Mythic Stone! I could forge\nyour %s with it,\nbut that takes 50000G.", tool); break;
    }
    talk_put(talk_put_words(5, t), 0xFFFF);
    if (forge == READY) { sound(GOOD_SOUND); for (uint32_t i = 0; i < 8; i += 2) MEM_W16(S_FORGED + i, 0); }
    forge = forge == ASKED ? SHOWN : NOTHING;
}
void forge_menu_answered(uint32_t answer) {
    if (g_view2_run || forge != SHOWN) return;
    forge = LEFT;
    if (answer != 1 || curse_in_hand() != BLESSED || h16(ITEM_HAND) != STONE || (int32_t)MEM_R32(MONEY) < FORGE_PRICE) return;
    forge = TAKEN;
    MEM_W32(MONEY, MEM_R32(MONEY) - FORGE_PRICE);
    MEM_W32(PLAYER_STATE, MEM_R32(PLAYER_STATE) & 0xE7FF7FFFu);         /* (as 800E8358 takes what is held) */
    between_call(&g_cpu, DROP_PICTURE, STONE, 0);
    between_call(&g_cpu, ITEM_GONE, ITEM_HAND, 0);
    between_call(&g_cpu, PUT_DOWN, 0, 0);
    for (uint32_t i = 0; i < 6; i += 2) MEM_W16(S_FORGED + i, MEM_R16(TOOL_HAND + i));
    between_call(&g_cpu, DROP_PICTURE, MEM_R16(TOOL_HAND), 0);
    for (uint32_t i = 0; i < 6; i += 2) MEM_W16(TOOL_HAND + i, 0);
    MEM_W16(S_FORGE_DAY, (uint16_t)(today() + FORGE_DAYS));
    sound(GOOD_SOUND);
}

/* ------------------------------------------------------------------ the Teleport Stone */
/* through a door of ours, made as the areas' are (800BBED8 takes it) */
static void warp_now(int area, int x, int y, int z) {
    if (mine_kind() >= 0) {                         /* out of the mine: as through its door, but to where we want */
        MEM_W16(MEM_R32(AREA_DATA) + 2, (uint16_t)(h16(MEM_R32(AREA_DATA)) == 67 ? 69 : 57));
        between_call(&g_cpu, 0x80112D10u, 0, 0);
    }
    for (uint32_t i = 0; i < 44; i += 2) MEM_W16(ENTRY + i, 0);
    MEM_W16(ENTRY + 2, (uint16_t)area);
    MEM_W32(ENTRY + 4, 0xFFFFFFFFu);
    MEM_W16(ENTRY + 10, 99);
    MEM_W16(ENTRY + 38, (uint16_t)x);
    MEM_W16(ENTRY + 40, (uint16_t)y);
    MEM_W16(ENTRY + 42, (uint16_t)z);
    MEM_W32(DOOR_TAKEN, ENTRY);
    MEM_W32(AREA_STEP, 3);
    MEM_W32(PLAYER_STATE, MEM_R32(PLAYER_STATE) | 0x400u);
    MEM_W32(MENU_FLAGS, MEM_R32(MENU_FLAGS) | 0x08000000u);
}
/* the bottom map's 15 places, some three squares from the door of each, then the two mines, inside: the lake's any
 * season with the stone (its way out is on the ice: out of Winter he is put on the shore) */
static const int16_t PLACE[TELEPORT_PLACES][4] = {
    { 0, -4257, 0, 2832 }, { 24, 591, 0, 1325 }, { 28, -2011, 0, -456 }, { 32, 1477, 0, -2812 }, { 36, -2547, 0, -1254 }, { 40, -2324, 0, -979 },
    { 44, 1303, 0, -3015 }, { 48, 559, 0, -78 }, { 52, 2809, 0, 3093 }, { 56, -6297, 560, 786 }, { 76, -6601, 80, 2411 }, { 72, -3299, -508, 9091 },
    { 68, -5492, -2016, 10568 }, { 64, -11103, -1404, 10152 }, { 60, -9742, 467, 1081 }, { 245, 1862, 0, -13 }, { 234, -97, 0, -2009 } };
static volatile int wanted = -1;
/* asked from the bottom screen: NULL, or why not */
const char *teleport_to(int place) {
    if (place < 0 || place >= TELEPORT_PLACES) return "";
    if ((MEM_R32(PLAYER_STATE) & NOT_NOW) || (MEM_R32(MENU_FLAGS) & (MENU_ON | 0x08000000u)) || MEM_R32(AREA_STEP)) return "Not now.";
    wanted = place;
    return NULL;
}
#define AREA 0x800A046Cu            /* the area he is in */
static void teleport(void) {
    if (wanted < 0 && (int)MEM_R32(AREA) >= 68 && (int)MEM_R32(AREA) < 71 && (int)MEM_R32(PLAYER_POS) == -10911 && (int)MEM_R32(PLAYER_POS + 8) == 9242) wanted = 12;
    int p = wanted;
    if (p < 0) return;
    wanted = -1;
    if ((MEM_R32(PLAYER_STATE) & NOT_NOW) || (MEM_R32(MENU_FLAGS) & (MENU_ON | 0x08000000u)) || MEM_R32(AREA_STEP)) return;
    int area = PLACE[p][0];
    if (area && area < 80) area += h16(DATE + 2) & 3;
    sound(GOOD_SOUND);
    warp_now(area, PLACE[p][1], PLACE[p][2], PLACE[p][3]);
}

/* ------------------------------------------------------------------ debugmode */
static volatile int asked;
void debug_do(int what) { if (g_cfg.debugmode) asked = what; }

static void ladder_here(int floor) {                /* under his feet, and it leads to that floor */
    int x, y;
    if (floor < 1) floor = 1;
    if (floor > 255) floor = 255;
    under_feet(&x, &y);
    if (x < 1) x = 1;
    if (x > 8) x = 8;
    if (y < 1) y = 1;
    if (y > 8) y = 8;
    MEM_W16(S_FLOOR, (uint16_t)(floor - 1));
    for (int i = 0, h = rows(); i < cols() * h; i++) if (MEM_R8(dug_at(i / h, i % h)) == 2) MEM_W8(dug_at(i / h, i % h), 1);
    MEM_W8(dug_at(x, y), 2);
    MEM_W16(MINE + 8, (uint16_t)x);
    MEM_W16(MINE + 10, (uint16_t)y);
}
static void go_down(int floor) {                    /* straight to a floor, once he says yes */
    if (!mine_on()) { say("Debug: only in a mine."); return; }
    ladder_here(floor);
    uint32_t regs[32];
    memcpy(regs, g_cpu.r, sizeof regs);
    g_cpu.r[29] -= 0x80;
    g_cpu.r[4] = 1; g_cpu.r[5] = (uint32_t)h16(MINE); g_cpu.r[6] = (uint32_t)h16(MINE + 8); g_cpu.r[7] = (uint32_t)h16(MINE + 10);
    call_addr(&g_cpu, 0x80112EC4u);
    memcpy(g_cpu.r, regs, sizeof regs);
}

static void full_set(void) {
    MEM_W32(MONEY, 9999999);
    MEM_W16(BAG_LEVEL, 2);
    MEM_W16(STAMINA_MOST, 250);
    MEM_W16(STAMINA, 250);
    MEM_W16(TIRED, 0);
    for (uint32_t t = 0; t < 5; t++) MEM_W16(PLAYER + 0x40 + t * 2, 0xFFFF);
    /* the tools: what is carried goes to its best, what is missing comes to the rucksack */
    int have[6] = { 0 };
    for (uint32_t i = 0; i < 9 + 64; i++) {
        uint32_t at = !i ? TOOL_HAND : i < 9 ? BAG_TOOLS + (i - 1) * 6 : TOOLBOX + (i - 9) * 6;
        int id = h16(at), tool = curse_tool(id), best = tool == ROD ? 57 : tool * 5 + 5;
        if (tool < 0) continue;
        have[tool] = 1;
        if (tool != ROD) MEM_W16(at + 2, 4);            /* its level */
        if (id == best) continue;
        if (i < 9) between_call(&g_cpu, DROP_PICTURE, (uint32_t)id, 0);
        MEM_W16(at, (uint16_t)best);
        if (i < 9) between_call(&g_cpu, LOAD_PICTURE, (uint32_t)best, 0);
    }
    for (uint32_t i = 0; i < 64; i++) {             /* out of the box, into the rucksack */
        uint32_t at = TOOLBOX + i * 6, to = 0;
        if (curse_tool(h16(at)) < 0) continue;
        for (uint32_t k = 0; k < 8 && !to; k++) if (!MEM_R16(BAG_TOOLS + k * 6)) to = BAG_TOOLS + k * 6;
        if (!to) break;
        for (uint32_t k = 0; k < 6; k += 2) { MEM_W16(to + k, MEM_R16(at + k)); MEM_W16(at + k, 0); }
        between_call(&g_cpu, LOAD_PICTURE, MEM_R16(to), 0);
    }
    for (int t = 0; t < 6; t++) {
        int best = t == ROD ? 57 : t * 5 + 5;
        if (have[t]) continue;
        uint32_t box = 0;
        for (uint32_t i = 0; i < 8 + 64 && !box; i++) {
            uint32_t at = i < 8 ? BAG_TOOLS + i * 6 : TOOLBOX + (i - 8) * 6;
            if (!MEM_R16(at)) box = at;
        }
        if (!box) continue;
        MEM_W16(box, (uint16_t)best);
        MEM_W16(box + 2, t == ROD ? 0 : 4);
        MEM_W16(box + 4, t == CAN ? 150 : 1);
        if (box < BAG_TOOLS + 48) between_call(&g_cpu, LOAD_PICTURE, (uint32_t)best, 0);
    }
    /* the cabinet, and the fridge for the food: what is new, and what is made of it */
    food_home();
    static const uint16_t more[] = { 155, 156, 157, 158, 226, 96, 97, 98, 122, 123, 124, 103 };
    int full = 0;
    for (int i = 0; i < NEW_ITEMS + (int)(sizeof more / sizeof *more); i++) {
        if (i == ITEM_BROKEN_POST || i == ITEM_GIANT || i == ITEM_HORSE_BAG) continue;
        if (i < NEW_ITEMS && (a_tool((int)NEW_ITEM + i) || (i >= ITEM_ADZUKI_SEEDS && i <= ITEM_SUNSWEET_SEEDS))) { if (!tool_at((int)NEW_ITEM + i)) give_tool((int)NEW_ITEM + i); continue; }
        int id = i < NEW_ITEMS ? (int)NEW_ITEM + i : more[i - NEW_ITEMS];
        full |= !stored(id, i < NEW_ITEMS && only_one(id) ? 1 : 9);
    }
    say(full ? "Debug: tools and money. The cabinet or the fridge is full." : "Debug: money, tools; new items in the cabinet, food in the fridge.");
}

/* the house, the other buildings, the kitchen's tools and every dish known; and what they are made of */
#define BOOK 0x80050B5Cu            /* 32 bytes a dish's way: +4 the dish, +6 how good, +8 the kitchen's tools, +10 eight things; up to 226 */
#define KNOWN 0x80071318u           /* 80 of 22 bytes: the same from +0 */
#define SOME_OF 0x80127404u         /* what 385-388 stand for, four each */
#define FRIDGE 0x80070D42u
#define BUILT 0x80070D06u           /* halfwords: the house (2 the bigger), the barn, the coop, the greenhouse */
#define KITCHEN_TOOLS 0x80070D04u
/* (an address gcc can't join with another: a .3dsx could not hold the sum, and would not load) */
static uint32_t alone(uint32_t at) { __asm__("" : "+r"(at)); return at; }
static uint32_t thing(uint32_t id) { return id >= 385 && id <= 388 ? MEM_R16(SOME_OF + (id - 385) * 8) : id; }
static void know(uint32_t dish, uint32_t good, uint32_t tools, const uint16_t *of) {
    uint32_t to = 0;
    for (uint32_t i = 0; i < 80; i++) {
        uint32_t at = alone(KNOWN + i * 22), id = MEM_R16(at);
        if (id == dish) return;
        if (!id && !to) to = at;
    }
    if (!to) return;
    MEM_W16(to, (uint16_t)dish);
    MEM_W16(to + 2, (uint16_t)good);
    MEM_W16(to + 4, (uint16_t)tools);
    for (uint32_t k = 0; k < 8; k++) MEM_W16(to + 6 + k * 2, of[k]);
}
/* the barn and the hen house, the bigger ones, with the three makers (80112160: 3 and 2, and their bits), feed for long */
#define STABLES_SET 0x80111F10u
#define OWNED_BITS 0x80070D30u
#define FEED 0x80070D38u            /* halfwords: lumber, fodder, -, fish food, chicken feed */
static void stables(void) {
    MEM_W16(BUILT + 2, 3);
    MEM_W16(BUILT + 4, 2);
    MEM_W32(OWNED_BITS, MEM_R32(OWNED_BITS) | 0x100300u);
    between_call(&g_cpu, FLAG_SET, 58, 1);
    between_call(&g_cpu, FLAG_SET, 60, 1);
    between_call(&g_cpu, STABLES_SET, 0, 0);
    if (MEM_R16(FEED + 2) < 500) MEM_W16(FEED + 2, 500);
    if (MEM_R16(FEED + 8) < 500) MEM_W16(FEED + 8, 500);
}
static void farm_animals(void) {
    int here = h16(KIND + 2);
    if (here == 4 || here == 5) { say("Debug: go out of the barn first."); return; }
    stables();
    for (int id = 26; id <= 30; id++) if (!tool_at(id)) give_tool(id);
    int n = products_farm(&g_cpu);
    say(n ? "Debug: cows, sheep and hens S to P, ready; feed, tools, makers." : "Debug: no room for more animals.");
}
static void all_built(void) {
    static const uint8_t flags[] = { 57, 58, 59, 60, 61, 62, 91, 92, 93, 103, 104, 105, 106, 107, 108, 109, 110 };
    int here = h16(KIND);
    if (here != 0 && here != 67 && here != 55) { say("Debug: go out to the farm first."); return; }
    MEM_W16(BUILT, 2);
    stables();
    MEM_W16(BUILT + 6, 1);
    MEM_W8(KITCHEN_TOOLS, 0xFF);
    for (unsigned i = 0; i < sizeof flags; i++) between_call(&g_cpu, FLAG_SET, flags[i], 1);
    for (uint32_t at = alone(BOOK); MEM_R16(at + 4) != 226 && at < BOOK + 200 * 32; at += 32) {
        uint16_t of[8];
        for (uint32_t k = 0; k < 8; k++) of[k] = (uint16_t)thing(MEM_R16(at + 10 + k * 2));
        know(MEM_R16(at + 4), MEM_R8(at + 6), MEM_R16(at + 8), of);
    }
    for (int r = 0; r < NEW_RECIPES; r++) {
        if (!recipe_on(r)) continue;
        uint16_t of[8] = { 0 };
        for (int k = 1; k < 6; k++) of[k - 1] = new_recipes[r][k];
        know(NEW_ITEM + new_recipes[r][0], 0, 0, of);
    }
    say("Debug: all built, the kitchen full, every dish known.");
}
/* what the known dishes (and the new ones) are made of, the k-th of the d-th; 0 none */
static int part_of(int d, int k) {
    if (d < NEW_RECIPES) return k < 5 && recipe_on(d) ? new_recipes[d][k + 1] : 0;
    uint32_t at = alone(KNOWN + (uint32_t)(d - NEW_RECIPES) * 22);
    return MEM_R16(at) ? h16(at + 6 + (uint32_t)k * 2) : 0;
}
static int part_of_any(int id) {
    for (int d = 0; d < NEW_RECIPES + 80; d++) for (int k = 0; k < 8; k++) if (part_of(d, k) == id) return 1;
    return 0;
}
static void all_food(void) {
    int left = 0;
    for (int d = 0; d < NEW_RECIPES + 80; d++) for (int k = 0; k < 8; k++) {
        int id = part_of(d, k);
        if (!id || stored_at(THE_FRIDGE, id, 9)) continue;
        for (uint32_t i = 0; i < 64; i++) {             /* full: something no dish needs goes to the cabinet for it */
            uint32_t at = THE_FRIDGE + i * 6;
            if (part_of_any(h16(at)) || !stored_at(CABINET, h16(at), many(at))) continue;
            for (uint32_t b = 0; b < 6; b += 2) MEM_W16(at + b, 0);
            break;
        }
        left += !stored_at(THE_FRIDGE, id, 9);
    }
    food_home();
    say(left ? "Debug: the fridge is full, some things are missing." : "Debug: all the known dishes need is in the fridge.");
}

static void best_goods(void) {
    int left = 0;
    for (uint32_t id = NEW_ITEM + ITEM_EGG_P; id <= NEW_ITEM + ITEM_YARN_X; id++) {
        int eaten = is_food((int)id);
        left += !put_in(eaten ? FRIDGE : 0x80071042u, 64, (int)id, 3);
    }
    say(left ? "Debug: no room for some of them." : "Debug: three of each: food in the fridge, wool and yarn in the cabinet.");
}
static void all_goods(void) {
    static const uint16_t S_M_L[] = { 290, 139, 142, 136, 145, 148 };
    int left = 0;
    for (int k = 0; k < 18; k++) { int id = S_M_L[k / 3] + k % 3; left += !put_in(is_food(id) ? FRIDGE : CABINET, 64, id, 3); }
    for (int id = 227; id <= 232; id++) left += !put_in(is_food(id) ? FRIDGE : CABINET, 64, id, 3);
    if (left) say("Debug: no room for some of them.");
}
static void do_debug(void) {
    int what = asked, floor = h16(S_FLOOR);
    if (!what) return;
    if ((MEM_R32(PLAYER_STATE) & NOT_NOW) || (MEM_R32(MENU_FLAGS) & MENU_ON)) return;       /* (when he stands still) */
    asked = 0;
    switch (what) {
    case DEBUG_FULL: full_set(); break;
    case DEBUG_JEWELS: give_bag((int)NEW_ITEM + ITEM_GODDESS_JEWEL, 9); give_bag((int)NEW_ITEM + ITEM_KAPPA_JEWEL, 9); break;
    case DEBUG_STONES: give_bag((int)NEW_ITEM + ITEM_MYTHIC_STONE, 1); if (!tool_at((int)NEW_ITEM + ITEM_TELEPORT_STONE)) give_tool((int)NEW_ITEM + ITEM_TELEPORT_STONE); say("Debug: a Mythic Stone and a Teleport Stone."); break;
    case DEBUG_SPRING: wanted = TELEPORT_SPRING_MINE; break;
    case DEBUG_LAKE: wanted = TELEPORT_LAKE_MINE; break;
    case DEBUG_FLOOR_1: go_down(floor + 1); break;
    case DEBUG_FLOOR_10: go_down(floor + 10); break;
    case DEBUG_FLOOR_50: go_down(floor + 50); break;
    case DEBUG_SPECIAL: {                           /* the next floor with something of its own */
        int f = floor + 1, lake = mine_kind() == LAKE;
        for (; f < 255; f++) {
            int hit = lake && curse_here(f) >= 0;
            for (int i = 0; i < 9; i++) hit |= (lake ? KAPPA_FLOOR : GODDESS_FLOOR)[i] == f;
            if (hit) break;
        }
        go_down(f);
        break;
    }
    case DEBUG_SEASON: MEM_W16(DATE + 2, (uint16_t)((h16(DATE + 2) + 1) & 3)); MEM_W16(S_TODAY, 0); say("Debug: the next season, once you leave this place."); break;
    case DEBUG_FORGET: for (uint32_t i = 4; i < 12; i += 2) MEM_W16(S + i, 0); say("Debug: the jewels and the stone can be found again."); break;
    case DEBUG_HOUSE: all_built(); break;
    case DEBUG_FOOD: all_food(); break;
    case DEBUG_BLESS: for (int i = 0; i < 6; i++) if (curse_state(i) < BLESSED) curse_set(i, BLESSED); say("Debug: the six tools are blessed."); break;
    case DEBUG_PRIZE: products_prize(); say("Debug: all animals: 10 hearts, a prize, 600 hours outside."); break;
    case DEBUG_GOODS: best_goods(); all_goods(); break;
    case DEBUG_ANIMALS: farm_animals(); break;
    case DEBUG_READY: products_ready(&g_cpu); say("Debug: milk, wool and eggs are ready again."); break;
    case DEBUG_NO_ANIMALS: say(products_gone() ? "Debug: gone, but for those here: go elsewhere for them." : "Debug: no animals left."); break;
    case DEBUG_BASKET: say(basket_carried() ? "Debug: you have it already." : h16(ITEM_HAND) ? "Debug: put away what is in your hands first." : (MEM_W16(GIVEN, 100), MEM_W16(GIVEN + 2, 0), MEM_W16(GIVEN + 4, 1), between_call(&g_cpu, GIVE_ITEM, GIVEN, 0), "Debug: a basket.")); break;
    case DEBUG_REST: MEM_W16(STAMINA, MEM_R16(STAMINA_MOST)); MEM_W16(TIRED, 0); break;
    case DEBUG_WIDE: go_down(floor - floor % 5 + 5); break;
    case DEBUG_TEN: MEM_W16(DATE + 8, 10); MEM_W16(DATE + 10, 0); say("Debug: 10 in the morning."); break;
    case DEBUG_PIT: if (!mine_on()) { say("Debug: only in a mine."); break; } { int x, y; under_feet(&x, &y); MEM_W8(cell(x, y), PIT); } break;
    case DEBUG_FINDS: give_bag((int)NEW_ITEM + ITEM_PIRATE_TREASURE, 2); give_bag((int)NEW_ITEM + ITEM_FISH_FOSSIL, 2); for (int k = 0; k < 3; k++) give_bag((int)NEW_ITEM + ITEM_ADZUKI + k, 2); break;
    case DEBUG_ORES: for (int k = 0; k < 6; k++) { static const uint8_t ORES[6] = { 124, 123, 122, 96, 97, 98 }; put_in(CABINET, 64, ORES[k], 9); } MEM_W32(MONEY, MEM_R32(MONEY) + 100000); say("Debug: 9 of each ore in the cabinet, 100000G."); break;
    case DEBUG_GIANT: case DEBUG_CART: case DEBUG_RIPE: giant_debug(what); break;
    case DEBUG_SHED: case DEBUG_STORM: case DEBUG_FIELD: shed_debug(what); break;
    case DEBUG_HORSE: case DEBUG_BAG: case DEBUG_BELL: case DEBUG_GREG: case DEBUG_WEATHER: case DEBUG_DAY: people_debug(what); break;
    case DEBUG_SPRITES: case DEBUG_SKILL: case DEBUG_TEA: sprite_debug(what); break;
    default: if (what >= 1 << 8) { cheat ^= (uint32_t)what; } break;
    }
}

/* ------------------------------------------------------------------ pitfalls and chests (minefinds) */
#define PRESSED 0x801231F8u
#define CROSS 0x40u
#define FALL_SOUND 7
#define OPEN_FOR 60                 /* ticks it stands open */
static void open_chest(int floor, int lake) {
    char t[64];
    int r = (int)roll(100), id = 0, n = 1;
    if (r < 45) {
        int gold = (300 + floor * 15 + (int)roll(400)) / 10 * 10;
        MEM_W32(MONEY, MEM_R32(MONEY) + (uint32_t)gold);
        snprintf(t, sizeof t, "The chest had %dG in it!", gold);
        say(t);
        return;
    }
    if (r < 65) { id = lake ? (int)NEW_ITEM + (floor < 100 ? ITEM_PERIDOT : floor < 180 ? ITEM_RUBY : ITEM_DIAMOND) : floor < 60 ? 123 : floor < 180 ? 122 : 96; n = 3; }
    else if (r < 80) id = (int)NEW_ITEM + ITEM_ELLI_LEAVES;
    else if (r < 88) id = (int)NEW_ITEM + ITEM_FISH_FOSSIL;
    else if (r < 92) id = (int)NEW_ITEM + ITEM_PIRATE_TREASURE;
    else id = 235;                                  /* a boot */
    if (n > 1 && g_cfg.bagstack && give_bag(id, n)) { say("There were three in the chest!"); return; }
    MEM_W16(GIVEN, (uint16_t)id);
    MEM_W16(GIVEN + 2, 0);
    MEM_W16(GIVEN + 4, 1);
    between_call(&g_cpu, GIVE_ITEM, GIVEN, 0);
}
/* as the yes to the ladder's question (801138A0) */
static void fall(int floor) {
    ladder_here(floor);
    between_call(&g_cpu, 0x800CB4E0u, 0, 0);
    MEM_W32(AREA_STEP, 5);
    between_call(&g_cpu, 0x80013328u, 10, 5);
    MEM_W32(AREA_WANTED, MEM_R32(AREA_WANTED) + 1);
    MEM_W16(MINE, MEM_R16(MINE) + 1);
    between_call(&g_cpu, FLAG_SET, 68, 1);
    MEM_W32(MINE + 1024, MEM_R32(MINE + 1024) | 0x2000u);
    mine_down();
}
static int special_floor(int f) {
    int lake = mine_kind() == LAKE;
    if (f >= 255 || (lake ? f == 8 || f == 19 || curse_here(f) >= 0 : f == 100)) return 1;
    for (int i = 0; i < 9; i++) if ((lake ? KAPPA_FLOOR : GODDESS_FLOOR)[i] == f) return 1;
    return 0;
}
static void surprises(void) {
    static int open_left;
    int x, y, floor = h16(S_FLOOR);
    if (!g_cfg.minefinds || !mine_on() || !stone_there || h16(S_BUILT) != floor + 1) return;
    if (open_left && !--open_left) for (int i = 0; i < cols() * rows(); i++) { uint32_t at = cell(i / rows(), i % rows()); if ((MEM_R8(at) & 15) == OPENED) MEM_W8(at, 0); }
    if ((MEM_R32(PLAYER_STATE) & NOT_NOW) || MEM_R32(AREA_STEP)) return;
    if (find_square((int32_t)MEM_R32(PLAYER_POS), (int32_t)MEM_R32(PLAYER_POS + 8), &x, &y) && MEM_R8(cell(x, y)) & PIT) {
        static const uint8_t COSTS[5] = { 20, 30, 40, 60, 70 };
        int n = 1 + (int)roll(5), k = 1;
        while (k < n && !special_floor(floor + k)) k++;     /* (never past a floor with something of its own) */
        n = k;
        int left = h16(STAMINA) - COSTS[n - 1];
        MEM_W16(STAMINA, (uint16_t)(left < 1 ? 1 : left));
        char t[64];
        MEM_W8(cell(x, y), 0);
        sound(FALL_SOUND);
        snprintf(t, sizeof t, n > 1 ? "A pitfall! You fell %d floors." : "A pitfall! You fell a floor.", n);
        say(t);
        fall(floor + n);
        return;
    }
    if (!(MEM_R32(PRESSED) & CROSS) || MEM_R16(ITEM_HAND) || !front(&x, &y, 300) || (MEM_R8(cell(x, y)) & 15) != CHEST) return;
    MEM_W8(cell(x, y), OPENED);
    open_left = OPEN_FOR;
    sound(GOOD_SOUND);
    open_chest(floor, mine_kind() == LAKE);
}

/* bagstack goes off only with no pile left: what is more than one in a place of the rucksack or in the hands, and what
 * is in the box, would be lost. Left so (switched off on the title screen), it stays on until there is none */
#define BASKET_AT 0x800712C0u
int stacks_left(void) {
    if (basket_box() && MEM_R16(BASKET_AT)) return 1;
    for (uint32_t i = 0; i < 9; i++) {
        uint32_t at = i < 8 ? BAG_ITEMS + i * 6 : ITEM_HAND;
        if (MEM_R16(at) && h16(at + 4) > 1) return 1;
    }
    return 0;
}
static void stacks_going(void) {
    static int kept;
    if (g_cfg.bagstack && !kept) return;
    if (!g_cfg.bagstack && !kept) {
        g_cfg.bagstack = 1;                         /* (basket_box asks for it) */
        if (stacks_left()) { kept = 1; say("Things are still stacked. Unstack them and empty the basket to turn it off."); return; }
        if (basket_box()) for (uint32_t i = 0; i < 56; i += 2) MEM_W16(BASKET_AT + i, 0);      /* as the game's own again */
        g_cfg.bagstack = 0;
        return;
    }
    if (stacks_left() || (MEM_R32(MENU_FLAGS) & MENU_ON)) return;
    kept = 0;                                       /* (the next tick switches it off) */
    g_cfg.bagstack = 0;
}

/* each farm tick */
void mine_tick(void) {
    if (g_view2_run) return;
    ours();
    shed_prices();
    stacks_going();
    new_day();
    do_debug();
    teleport();
    if (!g_cfg.bigmine && MEM_R16(COINS) != 10) MEM_W16(COINS, 10);
    if ((MEM_R32(MENU_FLAGS) & MENU_ON)) return;
    gems();
    if (cheat & DEBUG_LADDERS && g_cfg.debugmode && mine_on() && h16(S_BUILT) == h16(S_FLOOR) + 1) {      /* where they are */
        static int shown;
        int key = h16(S_FLOOR) + 1 + mine_kind() * 1000;
        if (shown != key || !(cheat & DEBUG_SHOWN)) for (int i = 0, h = rows(); i < cols() * h; i++) if (MEM_R8(cell(i / h, i % h)) & LADDER)
        {
            MEM_W8(dug_at(i / h, i % h), 2);
            draw_call(&g_cpu, 0x80113208u, (uint32_t)(i / h), (uint32_t)(i % h), 2, 0, 0, 0);
        }
        int x, y;
        under_feet(&x, &y);                         /* the one he goes down by */
        if (MEM_R8(dug_at(x, y)) == 2) { MEM_W16(MINE + 8, (uint16_t)x); MEM_W16(MINE + 10, (uint16_t)y); }
        shown = key;
        cheat |= DEBUG_SHOWN;
    } else cheat &= ~DEBUG_SHOWN;
    surprises();
    if (MEM_R32(PLAYER_STATE) & NOT_NOW) return;
    if (g_cfg.bigmine) merge_jewels();
    sort_tools();
    if (lost && !MEM_R16(ITEM_HAND)) {
        give_kept(lost, 1);
        say("It came back to you.");
        lost = 0;
    }
}

/* ------------------------------------------------------------------ the card */
#define CARD_FILE 0x80137830u
#define CARD_AT 0x7D00u
void mine_card_save(void) {
    ours();
    MEM_W32(CARD_FILE + CARD_AT, CARD_MARK);
    for (uint32_t i = 0; i < S_KEPT; i += 4) MEM_W32(CARD_FILE + CARD_AT + 4 + i, MEM_R32(S + i));
}
void mine_card_load(void) {
    sprite_loads_fresh();
    int there = MEM_R32(CARD_FILE + CARD_AT) == CARD_MARK;
    for (uint32_t i = 0; i < S_KEPT; i += 4) MEM_W32(S + i, there ? MEM_R32(CARD_FILE + CARD_AT + 4 + i) : 0);
    MEM_W32(S_OURS, CARD_MARK);
    new_items_renumber();
    if (MEM_R16(S_OTHERS_MARK) != OTHERS_MARK) for (uint32_t i = S_OTHERS; i <= S_OTHERS_MARK; i += 2) MEM_W16(i, i == S_OTHERS_MARK ? OTHERS_MARK : 0);
    MEM_W16(S_FLOOR, 0);
    MEM_W16(S_BUILT, 0);
}
