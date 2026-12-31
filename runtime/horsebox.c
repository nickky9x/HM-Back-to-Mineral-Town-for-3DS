/* The horse's two baskets (horsefree): 8 places each, as the one carried (shipbin.c has its menu: a page a basket).
 *
 * Its pictures show them in place of the two bags it has on the disc: when the game has loaded them (43 pieces of 16
 * colours in the VRAM, their places in the horse's file), the baskets are drawn over the bags, empty or full, in a copy
 * of the pieces the disc gave. Two of the 16 colours are the bags' but for some dots: those dots take the next colour,
 * the two become the wicker's. The baskets' drawings are this mod's own. */
#include "psx.h"
#include "psx_recomp.h"
#include "gpu.h"
#include <string.h>

#define HORSE 0x80075AD4u
#define GROWN 351
#define PIECES (HORSE + 148u)            /* word: where the pieces' places are listed: x, y, words, lines */
#define FILE_LOADED (HORSE + 140u)
#define CELS 43
#define COLOURS 1                        /* this one is the 16 colours */
#define NONE 127
#define RIM (0x8000 | 2 << 10 | 9 << 5 | 21)
#define MARK 0x3158424Fu                 /* "OBX1" */
#define CARD 0x80137830u
#define CARD_AT 0x7E00u
#define BIN_NEAR 900

/* where the near basket goes in each piece (x, y), and the far one, behind the horse's back */
static const int8_t AT[CELS][4] = {
    { 27, 16, 17, 5 }, { 0, 0, NONE, 0 }, { 14, 32, 31, 21 }, { 28, 15, 16, 4 }, { 30, 14, 16, 2 }, { 30, 15, 17, 4 },
    { 28, 15, 16, 4 }, { 30, 15, 17, 3 }, { 29, 16, 16, 4 }, { 12, 31, 30, 21 }, { 14, 32, 31, 21 }, { 14, 32, 32, 21 },
    { 14, 32, 31, 21 }, { 14, 32, 31, 21 }, { 14, 33, 32, 22 }, { 31, 17, 17, 4 }, { 31, 19, 17, 6 }, { 32, 16, 18, 3 },
    { 32, 15, 17, 2 }, { 31, 14, 16, 1 }, { 34, 17, 19, 4 }, { 16, 29, 32, 18 }, { 15, 30, 32, 19 }, { 15, 28, 32, 17 },
    { 14, 27, 32, 15 }, { 14, 26, 32, 15 }, { 18, 26, 35, 15 }, { 32, 16, 16, 4 }, { 31, 13, 16, 1 }, { 31, 12, 18, 1 },
    { 31, 16, NONE, 0 }, { 35, 14, 22, 0 }, { 14, 25, 32, 13 }, { 14, 26, 32, 13 }, { 14, 30, 32, 17 }, { 14, 31, 32, 20 },
    { 18, 30, 36, 19 }, { 32, 10, 17, -1 }, { 31, 10, 17, -1 }, { 32, 10, 17, -1 }, { 16, 26, 33, 15 }, { 16, 26, 33, 15 },
    { 15, 25, 32, 14 },
};
static const char EMPTY[] =
    "....DDFFFFDD...."
    "..DD42422424DD.."
    ".D424242242424D."
    "DD242424424242DD"
    "D4D2424224242D4D"
    "42DDD242242DDD24"
    "1424DDDFFDDD4241"
    ".24142144124142."
    ".42124122142124."
    ".2D1D41DD14D1D2."
    ".42124122142124."
    "..214214412412.."
    "..42D41DD14D24.."
    "...2142442412..."
    ".....221122.....";
static const char FULL[] =
    "....AAFEEECAA..."
    "..DAAAEEEEAAA6.."
    ".D4AAEEECAAA86D."
    "DD246EEECAAA82DD"
    "D4D242CC24882D4D"
    "42DDD242242DDD24"
    "1424DDDFFDDD4241"
    ".24142144124142."
    ".42124122142124."
    ".2D1D41DD14D1D2."
    ".42124122142124."
    "..214214412412.."
    "..42D41DD14D24.."
    "...2142442412..."
    ".....221122.....";
#define WIDE 16
#define HIGH 15

static uint16_t disc[CELS][12 * 80 / 2 + 1024], work[1025];
static uint16_t place[CELS][4];
static int have_disc, shown = -1;
static volatile int fresh;

static const uint16_t *vram_at(int x, int y, int w, int h) {
#ifdef __3DS__
    return gpu_vram_rect(x, y, w, h) + y * 1024 + x;
#else
    (void)w, (void)h;
    return gpu_vram() + y * 1024 + x;
#endif
}
static void send(int x, int y, int w, int h, const uint16_t *v) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)y << 16 | (uint32_t)x);
    gpu_write_gp0((uint32_t)h << 16 | (uint32_t)w);
    for (int i = 0; i < w * h; i += 2) gpu_write_gp0(v[i] | (uint32_t)v[i + 1] << 16);
}
static int dot(const uint16_t *p, int w, int x, int y) { return p[y * w + x / 4] >> (x & 3) * 4 & 15; }
static void paint(uint16_t *p, int w, int x, int y, int c) {
    uint16_t *at = p + y * w + x / 4;
    *at = (uint16_t)((*at & ~(15u << (x & 3) * 4)) | (uint32_t)c << (x & 3) * 4);
}
static void basket(uint16_t *p, int w, int h, int x, int y, const char *of, int behind) {
    for (int j = 0; j < HIGH; j++)
        for (int k = 0; k < WIDE; k++) {
            char v = of[j * WIDE + k];
            int px = x + k, py = y + j;
            if (v == '.' || px < 0 || py < 0 || px >= w * 4 || py >= h) continue;
            int was = dot(p, w, px, py);
            if (behind && was != 0 && was != 7 && was != 9 && was != 11 && was != 12 && was != 14) continue;
            paint(p, w, px, py, v <= '9' ? v - '0' : v - 'A' + 10);
        }
}

/* the pieces, as the disc has them (once: they are the same in every area) */
static int keep_disc(void) {
    uint32_t list = MEM_R32(PIECES);
    if (list < 0x80000000u || list >= 0x80200000u) return 0;
    for (uint32_t i = 0; i < CELS; i++) {
        for (uint32_t k = 0; k < 4; k++) place[i][k] = MEM_R16(list + i * 8 + k * 2);
        if (!place[i][2] || place[i][2] > 16 || !place[i][3] || place[i][2] * place[i][3] > (int)(sizeof disc[0] / 2) - 1
            || place[i][0] + place[i][2] > 1024 || place[i][1] + place[i][3] > 512) return 0;
    }
    if (place[COLOURS][2] != 16 || place[COLOURS][3] != 1) return 0;
    if (vram_at(place[COLOURS][0], place[COLOURS][1], 16, 1)[13] == RIM) return 0;      /* (a save state's: ours already) */
    for (int i = 0; i < CELS; i++) {
        const uint16_t *from = vram_at(place[i][0], place[i][1], place[i][2], place[i][3]);
        for (int j = 0; j < place[i][3]; j++) memcpy(disc[i] + j * place[i][2], from + j * 1024, place[i][2] * 2u);
    }
    return 1;
}

static int things(void) {
    if (MEM_R32(HORSE_BOX + HORSE_PLACES * 6) != MARK) return 0;
    for (uint32_t i = 0; i < HORSE_PLACES; i++) if (MEM_R16(HORSE_BOX + i * 6)) return 1;
    return 0;
}

/* its pictures were loaded (8010B728) */
void horse_fresh(void) { fresh = 1; }
/* a save state was loaded: its VRAM has the baskets it had then, or none */
void horse_state_loaded(void) { shown = -1; if (!have_disc) fresh = 1; }

static void dress(void) {
    if (!MEM_R32(FILE_LOADED) || MEM_R16(HORSE) != GROWN) { shown = -1; return; }
    if (fresh) {
        fresh = 0;
        shown = -1;
        if (!have_disc && !(have_disc = keep_disc())) return;
    }
    if (!have_disc) return;
    int full = things();
    if (shown == full) return;
    shown = full;
    for (int i = 0; i < CELS; i++) {
        int w = place[i][2], h = place[i][3];
        memcpy(work, disc[i], (size_t)(w * h) * 2);
        work[w * h] = 0;
        if (i == COLOURS) {
            work[13] = RIM;       /* the rim and the slats, and where the light falls */
            work[15] = 0x8000 | 5 << 10 | 14 << 5 | 27;
        } else {
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w * 4; x++) {
                    int c = dot(work, w, x, y);
                    if (c == 13 || c == 15) paint(work, w, x, y, c - 1);
                }
            const char *of = full ? FULL : EMPTY;
            if (AT[i][2] != NONE) basket(work, w, h, AT[i][2], AT[i][3], of, 1);
            basket(work, w, h, AT[i][0], AT[i][1], of, 0);
        }
        send(place[i][0], place[i][1], w, h, work);
    }
}

/* ------------------------------------------------------------------ what is in them */
void horse_box_ours(void) {
    if (MEM_R32(HORSE_BOX + HORSE_PLACES * 6) == MARK) return;
    for (uint32_t i = 0; i < HORSE_PLACES * 6; i += 2) MEM_W16(HORSE_BOX + i, 0);
    MEM_W32(HORSE_BOX + HORSE_PLACES * 6, MARK);
}
void horse_card_save(void) {
    horse_box_ours();
    for (uint32_t i = 0; i < HORSE_PLACES * 6 + 4; i += 4) MEM_W32(CARD + CARD_AT + i, MEM_R32(HORSE_BOX + i));
}
void horse_card_load(void) {
    int there = MEM_R32(CARD + CARD_AT + HORSE_PLACES * 6) == MARK;
    MEM_W32(HORSE_BOX + HORSE_PLACES * 6, 0);
    horse_box_ours();
    if (there) for (uint32_t i = 0; i < HORSE_PLACES * 6; i += 4) MEM_W32(HORSE_BOX + i, MEM_R32(CARD + CARD_AT + i));
}

/* he got off: by a shipping bin what it takes goes in */
void horse_box_at_bin(CPU *c) {
    int32_t x = (int32_t)MEM_R32(HORSE + 56), y = (int32_t)MEM_R32(HORSE + 60), z = (int32_t)MEM_R32(HORSE + 64);
    if (!things()) return;
    for (int32_t dx = -BIN_NEAR; dx <= BIN_NEAR; dx += 150)
        for (int32_t dz = -BIN_NEAR; dz <= BIN_NEAR; dz += 150)
            if (ship_bin_at(c, x + dx, y - 300, z + dz)) { horse_box_ship(c); return; }
}

void horse_box_tick(void) { if (g_cfg.horsefree && !g_view2_run) dress(); }
