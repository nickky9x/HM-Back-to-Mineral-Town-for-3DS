/* Sprinklers (sprinkler): Saibara makes them, they stand on a square of the farm's field or of the greenhouse, and
 * every morning the ground around them is watered: 3 x 3, 5 x 5, 7 x 7 squares.
 *
 * One is a thing as the game's stone (newitems.c copies its record): carried, piled, put down with the button on a
 * free square (the game's own 800C55FC writes its number there, so it is in the way and in the save like a stone) and
 * taken up again. What the game does not know is its picture, drawn here as the mine's rocks are (mine.c), and the
 * hammer, which leaves it alone.
 * The night's growing (800D7B8C) dries the ground; what is watered right after it grows the next night. */
#include "psx.h"
#include "psx_recomp.h"
#include "gpu.h"
#include <stdio.h>
#include <string.h>
#include "sprinkler_art.h"
#include "post_art.h"

#define FIRST ((int)NEW_ITEM + ITEM_SPRINKLER_1)
#define KINDS 3
#define AREA_KIND 0x800A0466u
#define FARM 1
#define HOTHOUSE 6
#define FARM_FIELD 0x80071DFCu
#define COLS 45
#define ROWS 25
#define SEASON 0x80070CF2u
#define WINTER 3
#define A_FILE_LBA 0x8005E430u
#define FIELD_AT 0x800DAF60u             /* (field, column, row): its 8 bytes, 0 none */
#define BED_PLACE 0x800D812Cu            /* (column, row, out, field): where it is */
#define DRAW_NOT 0x200u                  /* of the word at 8006C848 */

static uint32_t call(CPU *c, uint32_t f, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t s4, uint32_t s5) {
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
static int kind_of(int id) { return id >= FIRST && id < FIRST + KINDS ? id - FIRST : -1; }

/* put down with the button as a stone is (800D736C's 5) */
#define POST ((int)NEW_ITEM + ITEM_STONE_POST)
#define BROKEN ((int)NEW_ITEM + ITEM_BROKEN_POST)
int sprinkler_stands(uint32_t hand) { int id = (int16_t)MEM_R16(hand); return kind_of(id) >= 0 || id == POST; }

/* the hammer on it (800D88D0: field, column, row): nothing */
int sprinkler_hit(CPU *c) {
    uint32_t at = call(c, FIELD_AT, c->r[4], c->r[5], c->r[6], 0, 0, 0);
    return at && (kind_of((int16_t)MEM_R16(at)) >= 0 || (int16_t)MEM_R16(at) == POST || (int16_t)MEM_R16(at) == (int)NEW_ITEM + ITEM_GIANT);
}

/* ------------------------------------------------------------------ the morning */
static void water(CPU *c, uint32_t field, int col, int row) {
    uint32_t at = col < 0 || row < 0 ? 0 : call(c, FIELD_AT, field, (uint32_t)col, (uint32_t)row, 0, 0, 0);
    if (!at) return;
    int ground = MEM_R16(at + 2), thing = MEM_R16(at);
    if (thing == 54 && MEM_R8(at + 4)) return;                           /* (grass that has come up, as the can) */
    if (ground != 360 && ground != 362) return;
    MEM_W16(at + 2, (uint16_t)(ground + 1));
    if (thing == 360) MEM_W16(at, 361);
}
/* the day's end (800CECB0, right after the growing) */
void sprinkler_night(void) {
    if (!g_cfg.sprinkler || g_view2_run) return;
    CPU *c = &g_cpu;
    for (uint32_t field = 0; field < 2; field++) {
        if (!field && MEM_R16(SEASON) == WINTER) continue;
        for (int row = 0; row < (field ? 32 : ROWS); row++) for (int col = 0; col < (field ? 32 : COLS); col++) {
            uint32_t at = call(c, FIELD_AT, field, (uint32_t)col, (uint32_t)row, 0, 0, 0);
            int k = at ? kind_of((int16_t)MEM_R16(at)) : -1;
            if (k < 0) continue;
            for (int y = -k - 1; y <= k + 1; y++) for (int x = -k - 1; x <= k + 1; x++) water(c, field, col + x, row + y);
        }
    }
}

/* ------------------------------------------------------------------ its picture */
/* The three share the dots, 32 by 32 of 4 bits, each its colours. The place in the VRAM is one no area with a field
 * uses. The pieces are drawn by the game's own drawer, from a copy of the stone's record (as mine.c) with one part. */
#define PLACE_X 960
#define PLACE_Y 0
#define COLOURS_Y 32
#define REC 0x8001CD00u                  /* (RAM nothing reads, newitems.c): 48 bytes and */
#define DATA 0x8001CD90u                 /* 200 for each */
#define WORK 0x8001CFF0u
#define FIELD_SECTOR 28863u
#define OPEN_PICTURE 0x80015704u
#define PROJECT 0x800F5888u
#define DRAW_PICTURE 0x80015EE8u

static void send(int x, int y, int w, int h, const uint16_t *v) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)y << 16 | (uint32_t)x);
    gpu_write_gp0((uint32_t)h << 16 | (uint32_t)w);
    for (int i = 0; i < w * h; i += 2) gpu_write_gp0(v[i] | (uint32_t)v[i + 1] << 16);
}
static void half(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint32_t word(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
/* a picture of our own, 32 by 32 dots, sent to the VRAM at x, y with its colours at 960, pal_y, and the game's record of it (48
 * bytes at rec, 200 at data): as the stone's with this one part, its foot where the stone's is */
static int one_picture(uint32_t rec, uint32_t data, const uint8_t *from, int w, int h, int up, const uint16_t *pal, int x, int y, int pal_y);
int own_picture(uint32_t rec, uint32_t data, const uint8_t *from, int foot, const uint16_t *pal, int x, int y, int pal_y) {
    return one_picture(rec, data, from, 8, 32, 7 - foot, pal, x, y, pal_y);
}
/* ... of any size, w halfwords by h, its foot at its last row */
int own_picture_sized(uint32_t rec, uint32_t data, const uint8_t *from, int w, int h, const uint16_t *pal, int x, int y, int pal_y) {
    return one_picture(rec, data, from, w, h, 8 - h, pal, x, y, pal_y);
}
static int one_picture(uint32_t rec, uint32_t data, const uint8_t *from, int w, int h, int up, const uint16_t *pal, int x, int y, int pal_y) {
    static uint8_t stone[200];
    static int have;
    if (!have) {
        uint8_t raw[2352];
        if (!MEM_R32(A_FILE_LBA) || !cdrom_read_sector_raw(MEM_R32(A_FILE_LBA) + FIELD_SECTOR, raw)) return 0;
        memcpy(stone, raw + 24, sizeof stone);
        have = 1;
    }
    static uint16_t dots[22 * 64];
    int all = w * h;
    if (all > (int)(sizeof dots / 2)) return 0;
    for (int i = 0; i < all; i++) dots[i] = (uint16_t)(from[i * 2] | from[i * 2 + 1] << 8);
    send(x, y, w, h, dots);
    send(PLACE_X, pal_y, 16, 1, pal);
    uint8_t d[200];
    memcpy(d, stone, sizeof d);
    half(d + 36, x); half(d + 38, y); half(d + 40, w); half(d + 42, h);
    half(d + 44, PLACE_X); half(d + 46, pal_y);
    half(d + 92 + 4, -w * 2); half(d + 92 + 6, up);
    for (uint32_t i = 0; i < 200; i += 4) MEM_W32(data + i, word(d + i));
    between_call(&g_cpu, OPEN_PICTURE, rec, data);
    return 1;
}
#define POST_REC(k) (0x80105800u + (uint32_t)(k) * 48)          /* (the instructions of 80104EC8, as crops.c: room for 8; giant.c has the others) */
#define POST_DATA(k) (0x80105980u + (uint32_t)(k) * 200)
/* (what stands on the farm has snow on it in Winter, as the game's wooden posts) */
static int snowy(void) { return MEM_R16(AREA_KIND) == FARM && MEM_R16(SEASON) == WINTER; }
static const uint8_t *post_dots(int broken) { return snowy() ? broken ? SNOW_BROKEN_POST_DOTS : SNOW_POST_DOTS : broken ? BROKEN_POST_DOTS : POST_DOTS; }
static const uint16_t *post_pal(int broken) { return snowy() ? broken ? SNOW_BROKEN_POST_PAL : SNOW_POST_PAL : broken ? BROKEN_POST_PAL : POST_PAL; }
static int pictures(void) {
    for (int k = 0; k < KINDS; k++)
        if (!own_picture(REC + (uint32_t)k * 48, DATA + (uint32_t)k * 200, snowy() ? SNOW_SPRINKLER_DOTS : SPRINKLER_DOTS, SPRINKLER_FOOT, snowy() ? SNOW_SPRINKLER_PAL[k] : SPRINKLER_PAL[k], PLACE_X, PLACE_Y, PLACE_Y + COLOURS_Y + k)) return 0;
    static const int8_t FOOT = 30;
    return own_picture(POST_REC(0), POST_DATA(0), post_dots(0), FOOT, post_pal(0), PLACE_X + 8, 0, PLACE_Y + COLOURS_Y + 3)
        && own_picture(POST_REC(1), POST_DATA(1), post_dots(1), FOOT, post_pal(1), PLACE_X + 16, 0, PLACE_Y + COLOURS_Y + 4);
}

/* A post the hammer hit goes down into the ground: whole while the hammer lies on it, then in steps, the top of its picture that
 * much lower, by a record of its own (the last of the eight) */
#define SINKERS 9
#define SINK_WAIT 7                      /* drawings of the field */
#define SINK_STEP 2
static struct { int8_t on, field, broken; int16_t col, row; int age; } sinker[SINKERS];
void post_sinks(int field, int col, int row, int broken) {
    int i = 0;
    while (i < SINKERS - 1 && sinker[i].on) i++;
    sinker[i].on = 1; sinker[i].field = (int8_t)field; sinker[i].broken = (int8_t)broken;
    sinker[i].col = (int16_t)col; sinker[i].row = (int16_t)row; sinker[i].age = 0;
}
static uint32_t sinking(uint32_t field, int col, int row) {     /* the record to draw there, 0 none */
    for (int i = 0; i < SINKERS; i++) {
        if (!sinker[i].on || sinker[i].field != (int8_t)field || sinker[i].col != col || sinker[i].row != row) continue;
        int step = ++sinker[i].age - SINK_WAIT, k = sinker[i].broken, tall = k ? 15 : 23;
        if (step <= 0) return POST_REC(k);
        int down = tall * ((step + SINK_STEP - 1) / SINK_STEP) / 5;
        if (down >= tall) { sinker[i].on = 0; return 0; }
        if (!one_picture(POST_REC(7), POST_DATA(7), post_dots(k), 8, 31 - down, 7 - 30 + down, post_pal(k), PLACE_X + 8 + k * 8, 0, PLACE_Y + COLOURS_Y + 3 + k)) return 0;
        return POST_REC(7);
    }
    return 0;
}

static int there;                        /* the pictures are in the VRAM: sent again with each area and now and then (a menu or a save state may bring others) */

/* (the area's own drawing, 800DC148) */
void sprinkler_draw(CPU *c) {
    static int last;
    static uint32_t last_new;
    static int sink_area;
    int area = MEM_R16(AREA_KIND);
    static unsigned frames;
    if (area != last || !(++frames & 127)) { last = area; there = 0; last_new = 1; }
    if (area != sink_area) { sink_area = area; memset(sinker, 0, sizeof sinker); }
    if ((area != FARM && area != HOTHOUSE) || g_view2_run) return;
    if (MEM_R32(0x8006C848u) & DRAW_NOT) return;
    uint32_t field = area == HOTHOUSE;
    if (!field) giant_draw(c, last_new);
    last_new = 0;
    int any = 0;
    for (int i = 0; i < SINKERS; i++) any |= sinker[i].on;
    int rows = field ? 32 : ROWS, cols = field ? 32 : COLS;
    for (int row = 0; row < rows; row++) for (int col = 0; col < cols; col++) {
        uint32_t at = field ? call(c, FIELD_AT, 1, (uint32_t)col, (uint32_t)row, 0, 0, 0) : FARM_FIELD + (uint32_t)(row * COLS + col) * 8;
        int id = at ? (int16_t)MEM_R16(at) : 0, k = kind_of(id);
        if (id == POST) k = KINDS; else if (id == BROKEN) k = KINDS + 1;
        uint32_t sinks = k < 0 && any ? sinking(field, col, row) : 0;
        if (k < 0 && !sinks) continue;
        if (!there && !(there = pictures())) return;
        int x = col * 400 - 4050, z = 1250 - row * 400;
        if (field) {
            call(c, BED_PLACE, (uint32_t)col, (uint32_t)row, WORK + 24, 1, 0, 0);
            x = (int32_t)MEM_R32(WORK + 24) + 150;
            z = (int32_t)MEM_R32(WORK + 32) - 150;
        }
        MEM_W16(WORK, (uint16_t)x);
        MEM_W16(WORK + 2, (uint16_t)-100);
        MEM_W16(WORK + 4, (uint16_t)z);
        if (!call(c, PROJECT, WORK, WORK + 8, 0, 0, 0, 0)) continue;
        uint32_t list = MEM_R32(MEM_R32(0x8005E3C0u) + 288u) + (MEM_R32(WORK + 16) >> 2 << 2);
        call(c, DRAW_PICTURE, list, sinks ? sinks : k >= KINDS ? POST_REC(k - KINDS) : REC + (uint32_t)k * 48, 0, 0, MEM_R16(WORK + 8), MEM_R16(WORK + 12));
    }
}

/* ------------------------------------------------------------------ Saibara makes them */
/* Talked to with the watering can as the tool at hand and nothing carried, he asks (as Anna for her clothes, outfit.c:
 * the text his talk loads is written over): left and right choose which. Three pieces of its ore, from the rucksack or
 * the cabinet, and his price; it is ready at once. */
#define SAIBARA 4
#define ORES 3
#define PLAYER 0x80071A00u
#define TOOL_HAND 0x80071A84u
#define ITEM_HAND 0x80071A8Au
#define BAG 0x80071AC0u
#define CABINET 0x80071042u
#define BAG_LEVEL (PLAYER + 30)
#define MONEY 0x80071A5Cu
#define LOAD_PICTURE 0x800D6A94u
#define DROP_PICTURE 0x800D666Cu
#define MENU_CURSOR 0x8005E4A4u
#define PAD_STATE 0x8005E3A8u
#define PAD_LEFT 0x8000u
#define PAD_RIGHT 0x2000u
#define SOUND 0x8001FABCu
#define GOOD_SOUND 19
static const uint16_t ORE[KINDS] = { 124, 123, 122 };
static const int PRICE[KINDS] = { 5000, 10000, 20000 };
#define ADAMANTITE 98
#define ORICHALCUM 97
static const char *const ORE_NAME[KINDS] = { "copper", "silver", "gold" };
static int shop, pick, line_at;          /* shop: 1 the next text, 2 shown */
static uint32_t pad_was;

static void say(const char *s) {
    LOGI("%s", s);
#ifdef __3DS__
    ui_said(s);
#endif
}
static uint32_t bag_places(void) { int l = (int16_t)MEM_R16(BAG_LEVEL); return 2u << (l < 0 ? 0 : l > 2 ? 2 : l); }
static int many(uint32_t e) { return MEM_R16(e + 4) ? MEM_R16(e + 4) : 1; }
static int ores(int id, int take) {      /* how many; take: so many go */
    int n = 0;
    for (uint32_t i = 0; i < bag_places() + 64; i++) {
        int bag = i < bag_places();
        uint32_t e = bag ? BAG + i * 6 : CABINET + (i - bag_places()) * 6;
        if (MEM_R16(e) != id) continue;
        int has = many(e), k = take < has ? take : has;
        n += has;
        if (!k) continue;
        take -= k;
        if (k < has) { MEM_W16(e + 4, (uint16_t)(has - k)); continue; }
        for (uint32_t j = 0; j < 6; j += 2) MEM_W16(e + j, 0);
        if (bag) between_call(&g_cpu, DROP_PICTURE, (uint32_t)id, 0);
    }
    return n;
}
static int give(int id) {                /* 1 the rucksack, 2 the cabinet */
    int most = g_cfg.bagstack ? 9 : 1;
    for (int pass = 0; pass < 2; pass++) for (int w = 0; w < 2; w++) {
        uint32_t from = w ? CABINET : BAG, n = w ? 64 : bag_places();
        for (uint32_t i = 0; i < n; i++) {
            uint32_t e = from + i * 6;
            if (pass ? MEM_R16(e) != 0 : MEM_R16(e) != id || many(e) >= (w ? 99 : most)) continue;
            MEM_W16(e + 4, (uint16_t)(pass ? 1 : many(e) + 1));
            if (pass) { MEM_W16(e, (uint16_t)id); MEM_W16(e + 2, 0); }
            if (!w) between_call(&g_cpu, LOAD_PICTURE, (uint32_t)id, 0);
            return w + 1;
        }
    }
    return 0;
}

void sprinkler_talk_start(uint32_t villager, uint32_t player) {
    int tool = MEM_R16(TOOL_HAND);
    shop = 0;
    if (!g_cfg.sprinkler || g_view2_run || MEM_R16(villager) != SAIBARA || MEM_R16(player + 0x8A) || curse_tool(tool) != 4) return;
    pick = 0;
    for (int k = 0; k < KINDS; k++) if (ores(ORE[k], 0) >= ORES) pick = k;
    shop = 1;
}
#define LINE 27
static void put_pick(void) {
    static const char *const NAME[KINDS] = { "Copper 3x3", "Silver 5x5", "Gold 7x7" };
    uint32_t at = talk_put_words((uint32_t)line_at, "< ");
    at = talk_put_words(at, NAME[pick]);
    at = talk_put_words(at, " > ");
    at = talk_put_number(at, PRICE[pick]);
    at = talk_put_words(at, "G");
    while (at < (uint32_t)line_at + LINE) at = talk_put(at, 0x0FFD);
    talk_put(at, 0xFFFE);
}
void sprinkler_text_loaded(void) {
    if (g_view2_run) return;
    if (shop == 2) shop = 0;             /* another text: the question was left */
    if (shop != 1) return;
    shop = 2;
    talk_load_arrows();
    uint32_t at = talk_put_words(5, "A sprinkler? Bring 3 ore,\n1 Adamantite and 1 Orichalcum.| ");
    line_at = (int)at;
    put_pick();
    at = talk_put_words(at + LINE + 1, " Your shop, please.");
    talk_put(at, 0xFFFF);
}
/* each tick of the text's window (80022B98) */
void sprinkler_text_tick(CPU *c) {
    if (g_view2_run || shop != 2) return;
    uint32_t held = MEM_R32(MEM_R32(PAD_STATE)), pressed = held & ~pad_was;
    pad_was = held;
    if (!(pressed & (PAD_LEFT | PAD_RIGHT)) || MEM_R16(MENU_CURSOR) != 0) return;
    pick = (pick + (pressed & PAD_RIGHT ? 1 : KINDS - 1)) % KINDS;
    put_pick();
    talk_game_call(c, SOUND, 5, 0);
}
static void make(void) {
    char t[96];
    int n = ores(ORE[pick], 0);
    if (n < ORES) { snprintf(t, sizeof t, "It takes 3 %s ore: you have %d.", ORE_NAME[pick], n); say(t); return; }
    if (!ores(ADAMANTITE, 0) || !ores(ORICHALCUM, 0)) { say(ores(ADAMANTITE, 0) ? "It takes 1 Orichalcum too." : "It takes 1 Adamantite too."); return; }
    if ((int32_t)MEM_R32(MONEY) < PRICE[pick]) { snprintf(t, sizeof t, "It costs %dG.", PRICE[pick]); say(t); return; }
    int where = give(FIRST + pick);
    if (!where) { say("There is no room for it."); return; }
    ores(ORE[pick], ORES);
    ores(ADAMANTITE, 1);
    ores(ORICHALCUM, 1);
    MEM_W32(MONEY, MEM_R32(MONEY) - (uint32_t)PRICE[pick]);
    between_call(&g_cpu, SOUND, GOOD_SOUND, 0);
    say(where == 1 ? "The sprinkler is in your rucksack." : "The sprinkler is in your cabinet.");
}
/* a menu's answer, from 1. (Behind his table the talk goes on to his shop either way) */
void sprinkler_menu_answered(uint32_t answer) {
    if (g_view2_run || shop != 2) return;
    shop = 0;
    if (answer == 1) make();
}
