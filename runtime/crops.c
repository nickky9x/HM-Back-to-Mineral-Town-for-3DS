/* Crops of Story of Seasons: Friends of Mineral Town (soscrops): three autumn crops the game never had, the adzuki bean, the chili pepper and the sunsweet flower.
 *
 * A crop is its seeds' thing (newitems.c; the number a square of the field keeps) with a row of the table of crops: 8
 * halfwords, the season, the stage it is ripe at, the one it goes back to when picked (-1 none), the days of up to four
 * stages, and what is picked (a crop "of 10 days" is ripe after 9 nights). The table (the word at 8006C864) has 22 rows and no room after them: a copy of it with ours is
 * put where nothing reads, and everything of the game that asks it, the growing, the sprites, the picking, does the rest.
 * What the game does not know is their picture: they are drawn as another plant of the season, from a copy of its record
 * whose colours are ours.
 * (The giant ones: giant.c.) */
#include "psx.h"
#include "psx_recomp.h"
#include "gpu.h"
#include <stdio.h>
#include <string.h>

#define CLASSES_AT 0x8006C864u           /* -> the table of crops, 16 bytes each */
#define GAME_CLASSES 0x8004B044u
#define CLASSES 0x80106000u              /* (the instructions of 80104EC8, which run from the recompiled code, as the records of newitems.c) */
#define GAME_N 22
#define OURS 3
#define RECORDS 0x80070400u              /* the field's pictures, 48 bytes each */
#define COPY_N 12800                     /* ours are its rows from this on: 80106400 */
#define DATA 0x801064A0u                 /* 512 bytes each */
#define DATA_SIZE 512u
#define COLOURS_X 976                    /* VRAM no area with a field uses (sprinkler.c has what is left of it) */
#define COLOURS_Y 32
#define OPEN_PICTURE 0x80015704u
#define AREA_KIND 0x800A0466u

enum { ADZUKI, CHILI, SUNSWEET };
static const int16_t CLASS[OURS][8] = {
    { 2, 4, 3, 2, 2, 1, 4, (int16_t)(NEW_ITEM + ITEM_ADZUKI) },         /* 10 days, then 4 */
    { 2, 3, 2, 3, 3, 5, 0, (int16_t)(NEW_ITEM + ITEM_CHILI) },          /* 12, then 5 */
    { 2, 4, -1, 3, 2, 2, 2, (int16_t)(NEW_ITEM + ITEM_SUNSWEET) },      /* 10 */
};
/* drawn as the green pepper, the eggplant and the red magic red */
static const uint16_t LOOKS[OURS] = { 48, 44, 377 };
static int ours(int id) { id -= (int)NEW_ITEM + ITEM_ADZUKI_SEEDS; return id >= 0 && id < OURS ? id : -1; }

/* (800C74B4: is the tool one of the seeds, 34 to 54?) */
uint32_t crop_seeds(uint32_t tool) { return ours((int16_t)tool) < 0 ? tool : 44; }

/* each tick: the table */
void crops_tick(void) {
    for (uint32_t i = 0; i < GAME_N * 16; i += 4) { uint32_t v = MEM_R32(GAME_CLASSES + i); if (MEM_R32(CLASSES + i) != v) MEM_W32(CLASSES + i, v); }
    for (uint32_t k = 0; k < OURS; k++) for (uint32_t i = 0; i < 8; i++) {
        uint32_t at = CLASSES + (GAME_N + k) * 16 + i * 2;
        if (MEM_R16(at) != (uint16_t)CLASS[k][i]) MEM_W16(at, (uint16_t)CLASS[k][i]);
    }
    if (MEM_R32(CLASSES_AT) == GAME_CLASSES) MEM_W32(CLASSES_AT, CLASSES);
}

/* ------------------------------------------------------------------ the pictures */
/* one colour (15 bits): 0 the adzuki's plant, its green towards straw; 1 the chili's, the eggplant's purple to red; 2 the sunsweet,
 * red to orange; 3 its seeds' packet */
uint16_t crop_colour(int kind, uint16_t c) {
    int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
    if (!(c & 0x7FFF)) return c;
    switch (kind) {
    case 0: r = r * 5 / 4 + 4; b = b / 2; break;
    case 1: if (b <= g) return c; r = (r > b ? r : b) * 5 / 4 + 5; g = g / 3; b = b / 5; break;
    case 2: if (r * 5 <= g * 8 || r * 5 <= b * 8) return c; g = r * 9 / 16; b = r / 12; break;
    default: g = g * 5 / 8; break;
    }
    if (r > 31) r = 31;
    return (uint16_t)((c & 0x8000) | b << 10 | g << 5 | r);
}
static int made[OURS];                   /* 1 + the picture each copy is of, in this area */
#define ROWS 8                           /* each stage has its own colours */
static uint16_t colours[OURS][ROWS][16];
static int rows[OURS];
static int now_id;
void crops_forget(void) { memset(made, 0, sizeof made); }
/* (800D9510, 800D9FC4: what stands on a square about to be drawn) */
uint32_t crop_looks(uint32_t id) {
    now_id = ours((int16_t)id);
    return now_id < 0 ? id : LOOKS[now_id];
}
static void send_row(int x, int y, const uint16_t *v) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)y << 16 | (uint32_t)x);
    gpu_write_gp0(1u << 16 | 16u);
    for (int i = 0; i < 16; i += 2) gpu_write_gp0(v[i] | (uint32_t)v[i + 1] << 16);
}
/* (800D9538, 800DA2F8: which of the pictures it is) */
uint32_t crop_picture(uint32_t n) {
    int k = now_id;
    static int area;
    static unsigned calls;
    if (k < 0 || n >= 100 || g_view2_run) return n;
    if (MEM_R16(AREA_KIND) != area) { area = MEM_R16(AREA_KIND); crops_forget(); }
    uint32_t to = DATA + (uint32_t)k * DATA_SIZE, rec = RECORDS + (uint32_t)(COPY_N + k) * 48;
    if (made[k] != (int)n + 1) {
        uint32_t from = MEM_R32(RECORDS + n * 48 + 20);
        if (from < 0x80000000u || from >= 0x801FF000u || MEM_R32(from) != 14) return n;
        for (uint32_t i = 0; i < DATA_SIZE; i += 4) MEM_W32(to + i, MEM_R32(from + i));
        uint32_t rects = to + MEM_R32(to + 16), end = to + MEM_R32(to + 20);
        int found = 0;
        if (rects >= end || end > to + DATA_SIZE) return n;
        for (; rects < end; rects += 8) {
            if (MEM_R16(rects + 4) != 16 || MEM_R16(rects + 6) != 1 || found == ROWS) continue;
            int x = MEM_R16(rects), y = MEM_R16(rects + 2);
            if (x > 1008 || y > 511) return n;
#ifdef __3DS__
            const uint16_t *row = gpu_vram_rect(x, y, 16, 1) + y * 1024 + x;
#else
            const uint16_t *row = gpu_vram() + y * 1024 + x;
#endif
            for (int i = 0; i < 16; i++) colours[k][found][i] = crop_colour(k, row[i]);
            MEM_W16(rects, COLOURS_X);
            MEM_W16(rects + 2, (uint16_t)(COLOURS_Y + k * ROWS + found++));
        }
        if (!found) return n;
        rows[k] = found;
        between_call(&g_cpu, OPEN_PICTURE, rec, to);
        made[k] = (int)n + 1;
        calls = 1023;
    }
    if (!(++calls & 1023)) for (int j = 0; j < OURS; j++) for (int i = 0; made[j] && i < rows[j]; i++) send_row(COLOURS_X, COLOURS_Y + j * ROWS + i, colours[j][i]);        /* (now and then: a menu may have been there) */
    return COPY_N + (uint32_t)k;
}

static void say(const char *s) { mine_says(s); }
/* the vegetable a planted square gives (0 none: not a crop, grass, a flower), and the stage it is ripe at */
int crop_product(int id, int *ripe) {
    if (!((id >= 34 && id <= 54) || ours(id) >= 0)) return 0;
    int row = (int8_t)MEM_R8(0x8004B1A4u + (uint32_t)id * 40 + 3);
    if (row < 0 || row >= GAME_N + OURS) return 0;
    uint32_t at = CLASSES + (uint32_t)row * 16;
    int made_of = (int16_t)MEM_R16(at + 14);
    *ripe = (int16_t)MEM_R16(at + 2);
    return (made_of >= 65 && made_of <= 79) || made_of == (int)NEW_ITEM + ITEM_ADZUKI || made_of == (int)NEW_ITEM + ITEM_CHILI ? made_of : 0;
}

/* ------------------------------------------------------------------ Jeff's seeds */
/* Asked with the hoe as the tool at hand and nothing carried (as Saibara for his sprinklers, sprinkler.c) */
#define JEFF 1
#define HOE 1
#define SEASON 0x80070CF2u
#define PLAYER 0x80071A00u
#define TOOL_HAND 0x80071A84u
#define MONEY 0x80071A5Cu
#define MENU_CURSOR 0x8005E4A4u
#define PAD_STATE 0x8005E3A8u
#define PAD_LEFT 0x8000u
#define PAD_RIGHT 0x2000u
#define SOUND 0x8001FABCu
#define GOOD_SOUND 19
static const int SEED_PRICE[OURS] = { 300, 300, 1000 };
static int shop, who, pick, line_at;     /* shop: 1 the next text, 2 shown */
static uint32_t pad_was;
void crops_talk_start(uint32_t villager, uint32_t player) {
    shop = 0;
    who = MEM_R16(villager);
    if (!g_cfg.soscrops || g_view2_run || who != JEFF || MEM_R16(player + 0x8A) || curse_tool((int16_t)MEM_R16(TOOL_HAND)) != HOE) return;
    if (MEM_R16(SEASON) != 2) return;                      /* (they are sown in autumn, and in the greenhouse) */
    pick = 0;
    shop = 1;
}
#define LINE 27
static void put_pick(void) {
    static const char *const NAME[OURS] = { "Adzuki", "Chili", "Sunsweet" };
    uint32_t at = talk_put_words((uint32_t)line_at, "< ");
    at = talk_put_words(at, NAME[pick]);
    at = talk_put_words(at, " seeds > ");
    at = talk_put_number(at, SEED_PRICE[pick]);
    at = talk_put_words(at, "G");
    while (at < (uint32_t)line_at + LINE) at = talk_put(at, 0x0FFD);
    talk_put(at, 0xFFFE);
}
void crops_text_loaded(void) {
    if (g_view2_run) return;
    if (shop == 2) shop = 0;
    if (shop != 1) return;
    shop = 2;
    talk_load_arrows();
    uint32_t at = talk_put_words(5, "I have some new seeds.| ");
    line_at = (int)at;
    put_pick();
    talk_put(talk_put_words(at + LINE + 1, " No, thank you."), 0xFFFF);
}
void crops_text_tick(CPU *c) {
    if (g_view2_run || shop != 2 || who != JEFF) return;
    uint32_t held = MEM_R32(MEM_R32(PAD_STATE)), pressed = held & ~pad_was;
    pad_was = held;
    if (!(pressed & (PAD_LEFT | PAD_RIGHT)) || MEM_R16(MENU_CURSOR) != 0) return;
    pick = (pick + (pressed & PAD_RIGHT ? 1 : OURS - 1)) % OURS;
    put_pick();
    talk_game_call(c, SOUND, 5, 0);
}
void crops_menu_answered(uint32_t answer) {
    char t[64];
    if (g_view2_run || shop != 2) return;
    shop = 0;
    if (answer != 1) return;
    int price = SEED_PRICE[pick];
    if ((int32_t)MEM_R32(MONEY) < price) { snprintf(t, sizeof t, "It costs %dG.", price); say(t); return; }
    if (!mine_give_tool((int)NEW_ITEM + ITEM_ADZUKI_SEEDS + pick)) { say("There is no room for the seeds."); return; }
    say("The seeds are with your tools.");
    MEM_W32(MONEY, MEM_R32(MONEY) - (uint32_t)price);
    between_call(&g_cpu, SOUND, GOOD_SOUND, 0);
}

/* The vase (80070D0E its flower, bit 1 of 80070D30 it is there) knows the game's flowers alone, 81-85: the sunsweet stands in it as
 * the toy flower, whose kind it is, and is given back as itself (entry of 800F4B5C; 800C7D90). It is seen as itself too: the vase's
 * pictures (the record 80070790) have the toy flower by itself, 28 by 22 dots, and ours is put over it while it stands there */
#define TOY_FLOWER 84
uint32_t vase_takes(uint32_t item) {
    int ours = (item & 0xFFFF) == NEW_ITEM + ITEM_SUNSWEET;
    if (!MEM_R16(0x80070D0Eu) && (MEM_R32(0x80070D30u) & 2u)) MEM_W16(KEPT_VASE, (uint16_t)ours);
    return ours ? TOY_FLOWER : item;
}
uint32_t vase_gives(uint32_t item) {
    if (item != TOY_FLOWER || !MEM_R16(KEPT_VASE)) return item;
    MEM_W16(KEPT_VASE, 0);
    return NEW_ITEM + ITEM_SUNSWEET;
}
#define VASE_RECTS (0x80070790u + 28)     /* -> x, y, w, h, 8 bytes each: 10 the toy flower's, 11 its colours' */
static const uint16_t *vase_vram(int x, int y, int w, int h) {
#ifdef __3DS__
    return gpu_vram_rect(x, y, w, h) + y * 1024 + x;
#else
    (void)w, (void)h;
    return gpu_vram() + y * 1024 + x;
#endif
}
static void vase_send(int x, int y, int w, int h, const uint16_t *v) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)y << 16 | (uint32_t)x);
    gpu_write_gp0((uint32_t)h << 16 | (uint32_t)w);
    for (int i = 0; i < w * h; i += 2) gpu_write_gp0(v[i] | (uint32_t)v[i + 1] << 16);
}
/* 800F63F0 (the vase is about to be drawn; flower: what is in it) */
void vase_drawn(uint32_t flower) {
    enum { W = 7, H = 22, UP = 10 };
    static uint32_t last, kept;
    static uint16_t ours[W * H], our_pal[16], game[W * H], game_pal[16];
    static int have, saved;
    uint32_t now = (uint32_t)frame_count(), want = MEM_R16(KEPT_VASE);
    if (flower != TOY_FLOWER || g_view2_run) return;
    int again = now - last > 4 || want != kept || !(now & 127);           /* (a menu, another area: they may be the game's again) */
    last = now;
    kept = want;
    if (!again || (!want && !saved)) return;
    uint32_t r = MEM_R32(VASE_RECTS);
    if (r < 0x80000000u || r >= 0x801F0000u || MEM_R16(r + 84) != W || MEM_R16(r + 86) != H || MEM_R16(r + 92) != 16 || MEM_R16(r + 94) != 1) return;
    int x = MEM_R16(r + 80), y = MEM_R16(r + 82), px = MEM_R16(r + 88), py = MEM_R16(r + 90);
    if (x + W > 1024 || y + H > 512 || px + 16 > 1024 || py > 511) return;
    if (!have) {                        /* its upper part: the stem goes into the neck */
        uint8_t whole[512];
        if (!item_dots((int)NEW_ITEM + ITEM_SUNSWEET, whole, our_pal)) return;
        for (int v = 15; v <= 28; v++) for (int u = 0; u < W * 4; u++) {
            int d = whole[v * 16 + u / 2] >> (u & 1) * 4 & 15;
            if (v >= 26 && u > (v < 28 ? 20 : 18)) continue;
            if (v == 28 && u < 14) continue;
            ours[(v - UP) * W + u / 4] |= (uint16_t)(d << (u & 3) * 4);
        }
        have = 1;
    }
    uint16_t is[W * H];
    const uint16_t *from = vase_vram(x, y, W, H);
    for (int i = 0; i < H; i++) memcpy(is + i * W, from + i * 1024, W * 2);
    int mine = !memcmp(is, ours, sizeof is);
    if (!mine && want) {
        memcpy(game, is, sizeof game);
        memcpy(game_pal, vase_vram(px, py, 16, 1), sizeof game_pal);
        saved = 1;
        vase_send(x, y, W, H, ours);
        vase_send(px, py, 16, 1, our_pal);
    } else if (mine && !want) {
        vase_send(x, y, W, H, game);
        vase_send(px, py, 16, 1, game_pal);
    }
}
