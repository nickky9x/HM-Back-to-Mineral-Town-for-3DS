/* The fields and the crops of Story of Seasons: Friends of Mineral Town (soscrops): the field's levels, and three autumn
 * crops the game never had, the adzuki bean, the chili pepper and the sunsweet flower.
 *
 * A crop is its seeds' thing (newitems.c; the number a square of the field keeps) with a row of the table of crops: 8
 * halfwords, the season, the stage it is ripe at, the one it goes back to when picked (-1 none), the days of up to four
 * stages, and what is picked (a crop "of 10 days" is ripe after 9 nights). The table (the word at 8006C864) has 22 rows and no room after them: a copy of it with ours is
 * put where nothing reads, and everything of the game that asks it, the growing, the sprites, the picking, does the rest.
 * What the game does not know is their picture: they are drawn as another plant of the season, from a copy of its record
 * whose colours are ours.
 *
 * The level of the field, from 1 to 5, bought of Gotz from the second year on, says how many stars a crop may have; each
 * star over the first is a tenth of its price more. The stars are drawn when Zack pays (800F3D88), for the crops that went into
 * the bin since the last time. */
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

/* ------------------------------------------------------------------ the stars */
#define PRICES_YEAR 0x80070CF0u          /* halfwords: year, season */
#define LEVEL 0x8001C422u                /* in what mine.c keeps on the card: the field's level less one, */
#define SHIPPED 0x8001C424u              /* and 17 bytes: the crops in the bin since Zack paid last */
#define CROPS 17
#define SHIP_GOLD 0x800711F8u
#define ITEM_VALUE 0x800D603Cu
#define RANDOM 0x80012A34u
#define PAID_FLAG 160
static const uint8_t ODDS[5][5] = {      /* of 100, by the field's level: 1 star to 5 */
    { 85, 15, 0, 0, 0 }, { 45, 40, 15, 0, 0 }, { 20, 30, 35, 15, 0 }, { 10, 15, 25, 30, 20 }, { 0, 5, 15, 30, 50 },
};
static void say(const char *s) {
    LOGI("%s", s);
#ifdef __3DS__
    ui_said(s);
#endif
}
static int level(void) { int l = MEM_R16(LEVEL); return l > 4 ? 0 : l; }
int field_level(void) { return level() + 1; }
static int crop_of(int id) { return id >= 65 && id < 80 ? id - 65 : id == (int)NEW_ITEM + ITEM_ADZUKI ? 15 : id == (int)NEW_ITEM + ITEM_CHILI ? 16 : -1; }
/* so many of a thing went into the bin (or came out) */
void crops_shipped(int id, int n) {
    int i = crop_of(id);
    if (i < 0 || g_view2_run) return;
    int v = MEM_R8(SHIPPED + (uint32_t)i) + n;
    MEM_W8(SHIPPED + (uint32_t)i, (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v));
}
/* entry of 800F3D88: Zack takes what is in the bin */
void crops_paid(void) {
    if (g_view2_run || between_call(&g_cpu, 0x8001AF44u, PAID_FLAG, 0) == 1) return;
    int stars[5] = { 0 }, all = 0;
    uint32_t more = 0;
    for (uint32_t i = 0; i < CROPS; i++) {
        int n = MEM_R8(SHIPPED + i), id = i < 15 ? 65 + (int)i : (int)NEW_ITEM + (i == 15 ? ITEM_ADZUKI : ITEM_CHILI);
        MEM_W8(SHIPPED + i, 0);
        if (!n || !g_cfg.soscrops) continue;
        uint32_t price = between_call(&g_cpu, ITEM_VALUE, (uint32_t)id, 0);
        for (; n > 0; n--) {
            int r = (int)(between_call(&g_cpu, RANDOM, 100, 0) % 100), s = 0;
            while (s < 4 && r >= ODDS[level()][s]) r -= ODDS[level()][s++];
            stars[s]++;
            all++;
            more += price * (uint32_t)s / 10;
        }
    }
    if (!all || !MEM_R32(SHIP_GOLD)) return;
    MEM_W32(SHIP_GOLD, MEM_R32(SHIP_GOLD) + more);
    char t[120];
    int at = snprintf(t, sizeof t, "Crops:");
    for (int s = 0; s < 5; s++) if (stars[s]) at += snprintf(t + at, sizeof t - (size_t)at, " %d of %d star%s,", stars[s], s + 1, s ? "s" : "");
    snprintf(t + at, sizeof t - (size_t)at, " +%uG", (unsigned)more);
    say(t);
}

/* ------------------------------------------------------------------ Jeff's seeds and Gotz's field */
/* Asked with the hoe as the tool at hand and nothing carried (as Saibara for his sprinklers, sprinkler.c) */
#define JEFF 1
#define GOTZ 24
#define HOE 1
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
static const int LEVEL_PRICE[4] = { 20000, 50000, 100000, 300000 };
static int shop, who, pick, line_at;     /* shop: 1 the next text, 2 shown */
static uint32_t pad_was;
void crops_talk_start(uint32_t villager, uint32_t player) {
    shop = 0;
    who = MEM_R16(villager);
    if (!g_cfg.soscrops || g_view2_run || (who != JEFF && who != GOTZ) || MEM_R16(player + 0x8A) || curse_tool((int16_t)MEM_R16(TOOL_HAND)) != HOE) return;
    if (who == JEFF && MEM_R16(PRICES_YEAR + 2) != 2) return;                      /* (they are sown in autumn, and in the greenhouse) */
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
    char t[96];
    if (g_view2_run) return;
    if (shop == 2) shop = 0;
    if (shop != 1) return;
    shop = 2;
    if (who == JEFF) {
        talk_load_arrows();
        uint32_t at = talk_put_words(5, "I have some new seeds.| ");
        line_at = (int)at;
        put_pick();
        talk_put(talk_put_words(at + LINE + 1, " No, thank you."), 0xFFFF);
        return;
    }
    int l = level(), year = (int16_t)MEM_R16(PRICES_YEAR);
    if (l >= 4) snprintf(t, sizeof t, "Your field is of level 5.\nThere is nothing better.");
    else if (year < l + 1) snprintf(t, sizeof t, "Your field is of level %d.\nNext year I could make it\nbetter.", l + 1);
    else {
        snprintf(t, sizeof t, "Your field is of level %d.\nMake it better for %dG?| Yes, please.\n No, thank you.", l + 1, LEVEL_PRICE[l]);
        talk_put(talk_put_words(5, t), 0xFFFF);
        return;
    }
    talk_put(talk_put_words(5, t), 0xFFFF);
    shop = 0;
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
    int price = who == JEFF ? SEED_PRICE[pick] : LEVEL_PRICE[level() & 3];
    if ((int32_t)MEM_R32(MONEY) < price) { snprintf(t, sizeof t, "It costs %dG.", price); say(t); return; }
    if (who == JEFF) {
        if (!mine_give_tool((int)NEW_ITEM + ITEM_ADZUKI_SEEDS + pick)) { say("There is no room for the seeds."); return; }
        say("The seeds are with your tools.");
    } else {
        MEM_W16(LEVEL, (uint16_t)(level() + 1));
        snprintf(t, sizeof t, "Your field is of level %d now.", level() + 1);
        say(t);
    }
    MEM_W32(MONEY, MEM_R32(MONEY) - (uint32_t)price);
    between_call(&g_cpu, SOUND, GOOD_SOUND, 0);
}
