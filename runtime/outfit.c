/* Outfits: the farmer's overalls in another colour.
 *
 * The farm's part of the save has six bytes nothing uses between the farm's name and its flags
 * (80070D2A-80070D2F, always 0 in the game): 80070D2A is a mask of the outfits bought (bit n =
 * outfit n) and 80070D2C the outfit worn (0 = the overalls as they are; 1-11, 7 not used).
 *
 * The farmer's sprite builder (80016C08, called at 800CA210 with the screen's list of VRAM places
 * at sp+28) loads the body's palette (256 colours, place 0: rows 485 / 486 by screen, farmer 2's
 * 10 rows down) when it builds a frame. Right after it the palette's bluish colours (the overalls:
 * blue at least 4 over red and not under green) go through the outfit's colour matrix, and the row
 * is sent back. The tools in hand share that palette: their colours (224-255, and the bluish ones
 * of a few places below) keep theirs. */
#include "psx.h"
#include "psx_recomp.h"
#include "gpu.h"
#include <string.h>

#define WORN 0x80070D2Cu
#define OWNED 0x80070D2Au
#define PLAYER 0x80071A00u
#define OUTFITS 12
#define PAL_LEN 256

/* per outfit: the 3x3 matrix (rows r, g, b; 256 = 1.0), the lightening toward white and the scale */
static const int16_t MATRIX[OUTFITS][11] = {
    { 256, 0, 0, 0, 256, 0, 0, 0, 256, 0, 256 },        /* 0 the overalls */
    { -45, 56, 256, 246, -45, 20, 30, 100, -45, 0, 256 },   /* 1 red */
    { 56, 246, -45, -45, 56, 246, 246, -45, 56, 0, 256 },   /* 2 green */
    { 171, -85, 171, 171, 171, -85, -85, 171, 171, 0, 256 },/* 3 purple */
    { 77, 151, 28, 77, 151, 28, 77, 151, 28, 22, 112 },     /* 4 black */
    { 16, 32, 6, 125, 245, 45, 148, 290, 54, 0, 256 },      /* 5 aqua */
    { 158, 309, 57, 33, 64, 12, 98, 193, 36, 0, 256 },      /* 6 pink */
    { 256, 0, 0, 0, 256, 0, 0, 0, 256, 0, 256 },        /* 7 not used */
    { 152, 299, 55, 146, 286, 53, 22, 44, 8, 0, 256 },      /* 8 yellow */
    { 14, 28, 5, 139, 273, 51, 49, 95, 18, 0, 256 },        /* 9 emerald */
    { 225, 100, -69, -69, 225, 100, 100, -69, 225, 0, 256 },/* 10 teal */
    { 6, 12, 2, 5, 10, 2, 126, 247, 46, 0, 256 },           /* 11 dark blue */
};

int outfit_valid(int n) { return n >= 1 && n < OUTFITS && n != 7; }

static int clamp31(int v) { return v < 0 ? 0 : v > 31 ? 31 : v; }

static uint16_t recolour(uint16_t c, const int16_t *m) {
    if (!c) return 0;
    int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
    if (b - r < 4 || b < g) return c;               /* not the overalls' blue */
    int out[3];
    for (int i = 0; i < 3; i++) {
        int v = clamp31((m[i * 3] * r + m[i * 3 + 1] * g + m[i * 3 + 2] * b) >> 8);
        if (m[9]) v += (31 - v) * m[9] >> 8;
        if (m[10] != 256) v = v * m[10] >> 8;
        out[i] = clamp31(v);
    }
    uint16_t o = (uint16_t)(out[0] | out[1] << 5 | out[2] << 10 | (c & 0x8000));
    if (!(o & 0x7FFF)) o |= 0x400;                  /* not the see-through black */
    return o;
}

/* the colours of the tools in hand (they keep theirs) */
static void tool_colours(const uint16_t *pal, uint8_t *keep) {
    static const uint8_t SOME[12] = { 153, 166, 182, 186, 203, 217, 219, 88, 123, 130, 134, 149 };
    static const uint8_t GREY[4] = { 196, 206, 216, 222 };
    for (int i = 224; i < PAL_LEN; i++) keep[i] = 1;
    for (int k = 0; k < 12; k++) {
        uint16_t c = pal[SOME[k]];
        int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
        if (r < 7) continue;
        if (k < 7 ? (r >= 9 && b >= g + 4 && b > r + 5) : (b >= g + 2 && b > r + 3)) keep[SOME[k]] = 1;
    }
    for (int k = 0; k < 4; k++) {
        uint16_t c = pal[GREY[k]];
        int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
        int hi = r > g ? r : g, lo = r < g ? r : g;
        if (b > hi) hi = b;
        if (b < lo) lo = b;
        if (hi - lo >= 3 && r < b) keep[GREY[k]] = 1;
    }
}

/* a tool in this frame: its place (sp+40, from t5) is not -1, or the player's +612 is 72-171 */
static int tool_shown(CPU *c) {
    return (int32_t)MEM_R32(c->r[29] + 40) != -1 || (uint8_t)(MEM_R8(PLAYER + 612) - 72) < 100;
}

/* the rows recoloured last: the game's palette and ours (it loads a palette only when it changes) */
static struct { int x, y, outfit, tool, curse, palette, picture; uint16_t game[PAL_LEN], ours[PAL_LEN]; } done[4];

/* The cursed tools' colours (curse.c). The body's palettes with a tool have the tool's colours from 224 on; while
 * the fourth and fifth levels are charged the player strains, red in the face, and has another (176), where the
 * tool's are in among his: these */
static int tool_colour(int palette, int i) {        /* 0 none, 1 + which of the 32 (straining, the nearest of them) */
    static const uint8_t STRAIN[] = { 88, 123, 130, 149, 153, 166, 182, 186, 196, 206, 216, 222, 225, 229, 234, 240, 243, 247, 249, 251, 253, 255 };
    static const uint8_t LIKE[] = { 0, 0, 0, 1, 1, 2, 3, 4, 4, 5, 6, 7, 8, 9, 11, 13, 16, 17, 25, 26, 27, 28 };
    if (palette != 176) return i >= 224 ? i - 223 : 0;
    for (size_t k = 0; k < sizeof STRAIN; k++) if (STRAIN[k] == i) return 1 + LIKE[k];
    return 0;
}

/* the body's part of the picture being built (as 80016C08 finds it: place 128 is the body's), 12 bytes: its
 * picture's number, its palette's; 0 none */
static uint32_t parts_of(int *n) {
    uint32_t s = PLAYER + 608, steps = MEM_R32(s + 40) + MEM_R8(s + 4) * 4u;
    uint32_t step = MEM_R32(s + 44) + MEM_R16(steps + 2) + MEM_R8(s + 5) * 10u;
    *n = 0;
    if (MEM_R16(step) > 0xFFFDu) return 0;
    uint32_t picture = MEM_R32(s + 32) + MEM_R16(step) * 4u;
    *n = (int16_t)MEM_R16(picture);
    return MEM_R32(s + 36) + MEM_R16(picture + 2);
}

static uint32_t body_part(void) {
    int n;
    for (uint32_t part = parts_of(&n); n > 0; n--, part += 12)
        if (MEM_R8(part + 9) == 128) return part;
    return 0;
}

/* Two of the straining pictures (the hammer's and the axe's from behind) have one dot of the vein on the cap in a
 * colour of the tool: it takes the cap's nearest (167). The hoe's and the can's have
 * some of the glove's and the ear's on the tool. at: the picture's place in VRAM, 8 bits a dot */
static void cap_dot(int picture, int x, int y) {
    static const struct { int16_t picture; uint8_t x, y, colour, to; } DOT[] = { { 179, 6, 21, 182, 167 }, { 195, 8, 21, 196, 167 }, { 188, 23, 1, 188, 229 }, { 189, 23, 1, 188, 229 },
        { 188, 26, 24, 134, 130 }, { 188, 26, 25, 134, 130 }, { 189, 26, 24, 134, 130 }, { 189, 26, 25, 134, 130 }, { 180, 23, 14, 134, 149 }, { 181, 23, 14, 134, 149 } };
    for (size_t i = 0; i < sizeof DOT / sizeof DOT[0]; i++) {
        int high = (DOT[i].x & 1) * 8;
        if (DOT[i].picture != picture) continue;
        int vx = x + DOT[i].x / 2, vy = y + DOT[i].y;
        if (vx < 0 || vx >= 1024 || vy < 0 || vy >= 512) continue;
#ifdef __3DS__
        uint16_t two = gpu_vram_rect(vx, vy, 1, 1)[vy * 1024 + vx];
#else
        uint16_t two = gpu_vram()[vy * 1024 + vx];
#endif
        if ((two >> high & 255) != DOT[i].colour) continue;       /* (odd x: the high byte) */
        gpu_write_gp0(0xA0000000u);
        gpu_write_gp0((uint32_t)vy << 16 | (uint32_t)vx);
        gpu_write_gp0(1u << 16 | 1u);
        gpu_write_gp0((two & ~(255u << high)) | (uint32_t)DOT[i].to << high);
    }
}

static void send_row(int x, int y, const uint16_t *pal) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)y << 16 | (uint32_t)x);
    gpu_write_gp0(1u << 16 | PAL_LEN);
    for (int i = 0; i < PAL_LEN; i += 2) gpu_write_gp0(pal[i] | (uint32_t)pal[i + 1] << 16);
}

static void send_dots(int x, int y, int w, int h, const uint16_t *dots) {
    if (x < 0 || x + w > 1024 || y < 0 || y + h > 512) return;
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)y << 16 | (uint32_t)x);
    gpu_write_gp0((uint32_t)h << 16 | (uint32_t)w);
    int n = w * h;
    for (int i = 0; i < n; i += 2) gpu_write_gp0(dots[i] | (uint32_t)(i + 1 < n ? dots[i + 1] : 0) << 16);
}

/* The parts with 16 colours of their own (places 129 on): the trail of a swing (its palettes: one a level of the
 * tool) and, in the pictures of the can being filled (they come from the disc for it), the can */
#define FILLING 82
static void thin_parts(uint32_t places, int curse, int filling) {
    static struct { int picture, curse; uint16_t game[16], ours[16]; } did[10];
    int n;
    for (uint32_t part = parts_of(&n); n > 0; n--, part += 12) {
        int k = MEM_R8(part + 9) - 128, palette = MEM_R16(part + 2), picture = MEM_R16(part), w = 0, h = 0;
        if (k < 1 || k > 9 || (!filling && !((palette >= 218 && palette <= 223 && palette != 222) || palette == 249))) continue;
        uint32_t at = places + (uint32_t)k * 8;
        int x = (int16_t)MEM_R16(at), y = (int16_t)MEM_R16(at + 2);
        if (x < 0 || x + 16 > 1024 || y < 0 || y >= 512) continue;
#ifdef __3DS__
        const uint16_t *row = gpu_vram_rect(x, y, 16, 1) + y * 1024 + x;
#else
        const uint16_t *row = gpu_vram() + y * 1024 + x;
#endif
        if (memcmp(row, did[k].ours, sizeof did[k].ours)) memcpy(did[k].game, row, sizeof did[k].game);
        else if (did[k].picture == picture && did[k].curse == curse) row = NULL;       /* ours already */
        uint16_t pal[16];
        memcpy(pal, did[k].game, sizeof pal);
        curse_thin(pal, curse, !filling);
        const uint16_t *dots = curse_cel(filling, picture, curse & 3, pal, &w, &h);
        if (dots) send_dots((int16_t)MEM_R16(at + 4), (int16_t)MEM_R16(at + 6), w, h, dots);
        if (!row) continue;
        did[k].picture = picture;
        did[k].curse = curse;
        memcpy(did[k].ours, pal, sizeof pal);
        send_dots(x, y, 16, 1, pal);
    }
}

/* ------------------------------------------------------------------ fishing */
/* While he fishes the player's pictures are another file's (nine: the second its palette), where the rod has no
 * colours of its own: its dots (x | y << 6 | how light << 12), in three the pictures don't use. */
#define FISHING_FILE 0x8007C300u
static const uint16_t ROD_FIRST[9] = { 0, 40, 80, 130, 179, 214, 261, 318, 367 };
static const uint8_t ROD_SIZE[8][2] = { { 23, 43 }, { 24, 46 }, { 24, 46 }, { 23, 47 }, { 19, 55 }, { 23, 45 }, { 24, 45 }, { 19, 51 } };       /* in VRAM's halfwords */
static const uint16_t ROD_DOT[] = {
    0x13DB, 0x141B, 0x141C, 0x141D, 0x141E, 0x141F, 0x045B, 0x045C, 0x045D, 0x045E, 0x145F, 0x1460, 0x2461, 0x2462, 0x049E, 0x049F,
    0x04A0, 0x04A1, 0x14A2, 0x14A3, 0x24A4, 0x14E2, 0x04E3, 0x04E4, 0x14E5, 0x24E6, 0x1525, 0x0526, 0x2527, 0x2528, 0x2566, 0x1567,
    0x0568, 0x2569, 0x25A8, 0x15A9, 0x15AA, 0x25EA, 0x15EB, 0x262C, 0x26C9, 0x16CA, 0x16CB, 0x06CC, 0x16CD, 0x16CE, 0x16CF, 0x16D0,
    0x26D1, 0x2706, 0x2707, 0x2708, 0x2709, 0x270A, 0x270B, 0x170C, 0x170D, 0x170E, 0x170F, 0x1710, 0x0711, 0x1712, 0x1744, 0x2745,
    0x2746, 0x1747, 0x0748, 0x0749, 0x074A, 0x074D, 0x074E, 0x074F, 0x0750, 0x0751, 0x0752, 0x1782, 0x1783, 0x1784, 0x0792, 0x27C1,
    0x178F, 0x1790, 0x0791, 0x1792, 0x2793, 0x17CD, 0x17CE, 0x17CF, 0x17D0, 0x17D1, 0x17D2, 0x07D3, 0x180B, 0x180C, 0x280D, 0x280E,
    0x180F, 0x0810, 0x0811, 0x0812, 0x0813, 0x184A, 0x284B, 0x284C, 0x184D, 0x084E, 0x0888, 0x2889, 0x288A, 0x188B, 0x18C7, 0x28C8,
    0x28C9, 0x08CA, 0x1906, 0x2907, 0x1908, 0x1945, 0x2946, 0x0947, 0x2985, 0x0986, 0x29C4, 0x09C5, 0x2A03, 0x0A04, 0x1A42, 0x0A43,
    0x0A82, 0x1AC1, 0x1348, 0x1349, 0x134A, 0x134B, 0x1385, 0x2386, 0x2387, 0x2388, 0x1389, 0x138A, 0x138B, 0x138C, 0x23C4, 0x23C5,
    0x13C6, 0x03CA, 0x03CB, 0x13CC, 0x03CD, 0x2403, 0x1404, 0x040C, 0x140D, 0x140E, 0x2442, 0x044C, 0x044D, 0x144E, 0x2481, 0x048D,
    0x148E, 0x048F, 0x04CD, 0x04CE, 0x14CF, 0x150D, 0x050E, 0x050F, 0x2511, 0x254D, 0x254E, 0x254F, 0x068D, 0x168E, 0x068F, 0x16CD,
    0x16CE, 0x06CF, 0x2710, 0x2062, 0x2063, 0x009F, 0x00A0, 0x10A1, 0x10DC, 0x10DD, 0x10DE, 0x00DF, 0x111B, 0x111C, 0x011D, 0x1159,
    0x215A, 0x015B, 0x015C, 0x1197, 0x2198, 0x1199, 0x019A, 0x11D5, 0x21D6, 0x21D7, 0x01D8, 0x0214, 0x1215, 0x2216, 0x0217, 0x1254,
    0x1255, 0x0256, 0x2293, 0x2294, 0x1295, 0x1296, 0x0042, 0x0083, 0x1084, 0x10C5, 0x00C6, 0x1106, 0x1107, 0x1147, 0x1148, 0x1149,
    0x1188, 0x1189, 0x018A, 0x21C9, 0x21CA, 0x11CB, 0x220A, 0x220B, 0x020C, 0x124B, 0x224C, 0x124D, 0x128C, 0x228D, 0x128E, 0x22CD,
    0x22CE, 0x12CF, 0x230E, 0x230F, 0x0310, 0x234F, 0x2350, 0x0351, 0x2390, 0x1391, 0x0392, 0x03D0, 0x13D1, 0x03D2, 0x0411, 0x0412,
    0x0452, 0x0453, 0x0493, 0x1494, 0x14D4, 0x02C2, 0x02C3, 0x02C4, 0x12C5, 0x12C6, 0x12C7, 0x12C8, 0x0306, 0x0307, 0x1308, 0x1309,
    0x130A, 0x130B, 0x0349, 0x134A, 0x234B, 0x234C, 0x134D, 0x038B, 0x138C, 0x238D, 0x238E, 0x138F, 0x03CD, 0x13CE, 0x23CF, 0x13D0,
    0x13D1, 0x140F, 0x2410, 0x2411, 0x1412, 0x1450, 0x2451, 0x2452, 0x0453, 0x1457, 0x0491, 0x1492, 0x1493, 0x0494, 0x2496, 0x1497,
    0x14D3, 0x04D4, 0x04D5, 0x24D6, 0x24D7, 0x0514, 0x0515, 0x1516, 0x2517, 0x0555, 0x0556, 0x2557, 0x0596, 0x2597, 0x0041, 0x0042,
    0x0083, 0x1084, 0x1085, 0x10C4, 0x10C5, 0x10C6, 0x10C7, 0x1106, 0x1107, 0x1108, 0x0147, 0x1148, 0x1149, 0x114A, 0x0188, 0x1189,
    0x118A, 0x118B, 0x01C9, 0x11CA, 0x11CB, 0x01CC, 0x020A, 0x120B, 0x220C, 0x020D, 0x024B, 0x224C, 0x224D, 0x024E, 0x028C, 0x228D,
    0x228E, 0x228F, 0x02CD, 0x22CE, 0x12CF, 0x230E, 0x230F, 0x0310, 0x234E, 0x234F, 0x1350, 0x038F, 0x2390, 0x13D0, 0x23D1,
};
static const uint8_t ROD_COLOUR[3] = { 9, 44, 47 };

static const uint16_t *vram_rect(int x, int y, int w, int h) {
#ifdef __3DS__
    return gpu_vram_rect(x, y, w, h) + y * 1024 + x;
#else
    return gpu_vram() + y * 1024 + x;
#endif
}

static void fishing_rod(int picture, int x, int y) {
    static uint16_t dots[24 * 56];
    int k = picture == 0 ? 0 : picture - 1;
    if (picture == 1 || k < 0 || k > 7) return;
    int w = ROD_SIZE[k][0], h = ROD_SIZE[k][1];
    if (x < 0 || x + w > 1024 || y < 0 || y + h > 512) return;
    const uint16_t *d = &ROD_DOT[ROD_FIRST[k]], *end = &ROD_DOT[ROD_FIRST[k + 1]];
    int fx = d[0] & 63, fy = d[0] >> 6 & 63, is = vram_rect(x + fx / 2, y + fy, 1, 1)[0] >> (fx & 1) * 8 & 255;
    if (is == ROD_COLOUR[d[0] >> 12]) return;               /* ours already */
    const uint16_t *from = vram_rect(x, y, w, h);
    for (int j = 0; j < h; j++) memcpy(dots + j * w, from + j * 1024, (size_t)w * 2);
    for (; d < end; d++) {
        uint16_t *two = &dots[(d[0] >> 6 & 63) * w + (d[0] & 63) / 2];
        int high = (d[0] & 1) * 8;
        *two = (uint16_t)((*two & ~(255 << high)) | ROD_COLOUR[d[0] >> 12] << high);
    }
    send_dots(x, y, w, h, dots);
}

/* the float, in the air and in the water (4 bits a dot, 8 wide): red and yellow, the game's
 * put back after */
static const uint16_t FLOAT_AT[4][4] = { { 832, 124, 16, 1 }, { 859, 18, 2, 10 }, { 832, 123, 16, 1 }, { 859, 28, 2, 12 } };
#define RGB5(c) ((uint16_t)(0x8000 | ((c) >> 19 & 31) | ((c) >> 11 & 31) << 5 | ((c) >> 3 & 31) << 10))
static const uint16_t FLOAT_PAL[16] = { 0, RGB5(0x401008), RGB5(0x780c08), RGB5(0xa01a14), RGB5(0xd83028), RGB5(0xff6660), RGB5(0xffb0a8), RGB5(0xb89038),
    RGB5(0xe8b840), RGB5(0xffd868), RGB5(0xfff89f), RGB5(0xfffde0) };
static const char *const FLOAT_ROWS[2][12] = {
    { "00033000", "00354300", "03565420", "03565320", "13454321", "11233211", "08aba980", "089aa970", "00899800", "00077000" },
    { "00043000", "00043000", "00043000", "00454300", "04665430", "24665432", "23554332", "11233211", "71111177", "08aaa880", "00999800", "00077000" } };
static void fishing_float(int rod) {
    static uint16_t game[4][32], ours[4][32];
    static int on, ticks;
    if (!rod && !on) return;
    if (rod && on && ticks++ & 15) return;
    for (int i = 0; i < 4; i++) {
        const uint16_t *r = FLOAT_AT[i];
        uint16_t now[32];
        int w = r[2], h = r[3], n = w * h;
        const uint16_t *from = vram_rect(r[0], r[1], w, h);
        for (int j = 0; j < h; j++) memcpy(now + j * w, from + j * 1024, (size_t)w * 2);
        bool is = !memcmp(now, ours[i], (size_t)n * 2);
        if (!rod) { if (is) send_dots(r[0], r[1], w, h, game[i]); continue; }
        if (is && on) continue;
        memcpy(game[i], now, sizeof now);
        if (h == 1) memcpy(ours[i], FLOAT_PAL, 32);
        else for (int j = 0; j < n; j++) {
            const char *s = FLOAT_ROWS[i / 2][j / 2] + (j & 1) * 4;
            ours[i][j] = 0;
            for (int k = 0; k < 4; k++) ours[i][j] |= (uint16_t)((s[k] <= '9' ? s[k] - '0' : s[k] - 'a' + 10) << k * 4);
        }
        send_dots(r[0], r[1], w, h, ours[i]);
    }
    on = rod;
}

#define SOWS 83
#define RINGS 80                         /* (+60: what the player does) the bell */
void outfit_player_built(CPU *c) {
    int outfit = p2_drawing() ? 0 : (int16_t)MEM_R16(WORN);
    if (!outfit_valid(outfit)) outfit = 0;
    int tool = tool_shown(c), filling = MEM_R16(PLAYER + 60) == FILLING;
    int curse = (tool || filling) && !p2_drawing() ? curse_glow() : CURSE_NONE;
    uint32_t places = MEM_R32(c->r[29] + 28);
    if (places < 0x80000000u || places >= 0x80200000u) return;
    uint16_t rods[3];
    int rod = !p2_drawing() && MEM_R32(PLAYER + 632) == FISHING_FILE ? curse_rod_colours(rods) : 0;
    if (!p2_drawing()) fishing_float(g_cfg.bigmine && MEM_R32(PLAYER + 632) == FISHING_FILE);
    if (rod) {
        uint32_t him = body_part();
        if (him) fishing_rod(MEM_R16(him), (int16_t)MEM_R16(places + 4), (int16_t)MEM_R16(places + 6));
        curse = CURSE_NONE;
    }
    if (curse) thin_parts(places, curse, filling);
    if (filling) curse = CURSE_NONE;        /* (no tool in the body's) */
    int bell = !p2_drawing() && MEM_R16(PLAYER + 60) == RINGS && bell_is_mystrile();
    int bag = !p2_drawing() && MEM_R16(PLAYER + 60) == SOWS ? (int)MEM_R16(PLAYER + 0x84) - (int)(NEW_ITEM + ITEM_ADZUKI_SEEDS) : -1;
    static int last_bag = -1;                   /* (the last of them is gone before he is done) */
    if (bag > 2) bag = -1;
    if (MEM_R16(PLAYER + 60) != SOWS) last_bag = -1;
    else if (bag >= 0) last_bag = bag;
    else if (!p2_drawing() && !MEM_R16(PLAYER + 0x84)) bag = last_bag;
    if (bell || bag >= 0) curse = CURSE_NONE;
    uint32_t part = curse ? body_part() : 0;
    int palette = part ? MEM_R16(part + 2) : 0, picture = 0, w = 0, h = 0;
    if (rod) curse = 8 + rod;
    if (bell) curse = 16;
    if (bag >= 0) curse = 17 + bag;
    int x = (int16_t)MEM_R16(places), y = (int16_t)MEM_R16(places + 2);
    if (x < 0 || x + PAL_LEN > 1024 || y < 0 || y >= 512) return;
    uint16_t spare[PAL_LEN];
    const uint16_t *dots = part ? curse_cel(0, MEM_R16(part), curse, spare, &w, &h) : NULL;      /* painted by the player */
    if (dots) {
        picture = MEM_R16(part);
        send_dots((int16_t)MEM_R16(places + 4), (int16_t)MEM_R16(places + 6), w, h, dots);
    } else if (palette == 176) cap_dot(MEM_R16(part), (int16_t)MEM_R16(places + 4), (int16_t)MEM_R16(places + 6));
#ifdef __3DS__
    const uint16_t *row = gpu_vram_rect(x, y, PAL_LEN, 1) + y * 1024 + x;     /* (waits only for what writes there) */
#else
    const uint16_t *row = gpu_vram() + y * 1024 + x;
#endif
    int slot = -1;
    for (int i = 0; i < 4; i++) if (done[i].y == y && done[i].x == x) { slot = i; break; }
    if (slot >= 0 && !memcmp(row, done[slot].ours, sizeof done[slot].ours)) {
        if (done[slot].outfit == outfit && done[slot].curse == curse && done[slot].palette == palette && done[slot].picture == picture && (!outfit || done[slot].tool == tool)) return;    /* ours already */
    } else {
        if (!outfit && !curse) return;                      /* the game's, and the overalls */
        if (slot < 0) {
            static int next;
            slot = next++ & 3;
        }
        done[slot].x = x;
        done[slot].y = y;
        memcpy(done[slot].game, row, sizeof done[slot].game);
    }
    uint16_t *pal = done[slot].ours;
    memcpy(pal, done[slot].game, sizeof done[slot].ours);
    if (outfit || curse) {
        uint8_t keep[PAL_LEN] = { 0 };
        if (tool) tool_colours(pal, keep);
        for (int i = 0; i < PAL_LEN; i++) {
            if (!keep[i]) { if (outfit) pal[i] = recolour(pal[i], MATRIX[outfit]); }
            int shade = curse && !rod && !bell && bag < 0 ? tool_colour(palette, i) : 0;
            if (shade) pal[i] = (uint16_t)curse_shade(done[slot].game[i], curse, shade - 1);
        }
    }
    if (bell) for (int i = 157; i <= 190; i++) {      /* (the bell's own: gold from dark to light) */
        int l = done[slot].game[i] & 31;
        pal[i] = (uint16_t)(0x8000 | (1 + l * 25 / 31) | (1 + l * 28 / 31) << 5 | (5 + l * 26 / 31) << 10);
    }
    if (bag >= 0) for (int i = 224; i <= 254; i++) {     /* (a seed bag's: those of the bag he has in the rucksack) */
        static const uint8_t FULL[3][3] = { { 22, 7, 10 }, { 30, 6, 5 }, { 28, 18, 6 } };
        int r = done[slot].game[i] & 31, g = done[slot].game[i] >> 5 & 31, b = done[slot].game[i] >> 10 & 31, l = r > b ? r : b, grey = r < b ? (r < g ? r : g) : (b < g ? b : g);
        int v[3];
        for (int k = 0; k < 3; k++) { v[k] = FULL[bag][k] * l / 31 + grey / 2; if (v[k] > 31) v[k] = 31; }
        pal[i] = (uint16_t)(0x8000 | v[0] | v[1] << 5 | v[2] << 10);
    }
    if (rod) for (int i = 0; i < 3; i++) pal[ROD_COLOUR[i]] = rods[i] | 0x8000;
    done[slot].curse = curse;
    if (dots) curse_cel(0, picture, curse, pal, &w, &h);
    done[slot].palette = palette;
    done[slot].picture = picture;
    done[slot].outfit = outfit;
    done[slot].tool = tool;
    send_row(x, y, pal);
}

/* Anna sells them (outfitshop). Talking to a villager with X (800C8808: s0 the villager, id at +0;
 * Anna is 13) starts the villager's talk script at 800C88F0; the usual talk, X on the villager in
 * front (800C8FA8: s0 the player, s1 the villager), at 800C9048 (the hook just after, 800C9050). With empty hands (a gift goes on as
 * ever) the first text Anna's talk loads is written over (as the Chef's, sprites.c): a menu whose
 * first answer picks the outfit with left / right (its price, or "wear" for one bought and the
 * overalls) and the second leaves. The answer buys (3000G) and puts it on at once. */
#define ANNA 13
#define PRICE 3000
#define MONEY 0x80071A5Cu
#define HELD_ITEM 0x8Au             /* the player's item in hand (+08A) */
#define MENU_CURSOR 0x8005E4A4u     /* halfword: the menu's line under the cursor (0 the first answer) */
#define PAD_STATE 0x8005E3A8u
#define PAD_LEFT 0x8000u
#define PAD_RIGHT 0x2000u
#define SOUND 0x8001FABCu
#define TEXT_BUF 0x8006E110u        /* the text being shown */
#define MAP 0x8009F790u             /* the loaded area's map number */
#define ANNA_HOUSE 166
#define TEXT_HEAD 5
#define FIELD 24
#define PICKS 11

static const uint8_t ORDER[PICKS] = { 0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 11 };
static const char *const NAME_PT[OUTFITS] = { "Macacão", "Vermelho", "Verde", "Roxo", "Preto", "Ciano", "Rosa",
                                              "", "Amarelo", "Esmeralda", "Turquesa", "Azul escuro" };
static const char *const NAME_EN[OUTFITS] = { "Overalls", "Red", "Green", "Purple", "Black", "Aqua", "Pink",
                                              "", "Yellow", "Emerald", "Teal", "Dark blue" };
static int shop, pick, field_at;    /* shop: 1 wanted (the next text), 2 shown */
static uint32_t pad_was;

static int owned(int o) { return o == 0 || (MEM_R16(OWNED) >> o & 1); }

void outfit_talk_start(uint32_t villager, uint32_t player) {
    if (!g_cfg.outfitshop || g_view2_run) return;
    if (MEM_R16(villager) != ANNA || MEM_R16(player + HELD_ITEM)) return;
    if (MEM_R16(MAP) != ANNA_HOUSE) return;     /* only in her house (any season) */
    int worn = (int16_t)MEM_R16(WORN);
    pick = 0;
    for (int i = 0; i < PICKS; i++) if (ORDER[i] == worn) pick = i;
    shop = 1;
}

static uint32_t put_pick(uint32_t at) {
    uint32_t start = at;
    int o = ORDER[pick];
    at = talk_put_words(at, "< ");
    at = talk_put_words(at, (GAME_PT ? NAME_PT : NAME_EN)[o]);
    at = talk_put_words(at, " > ");
    if (o == (int16_t)MEM_R16(WORN)) at = talk_put_words(at, GAME_PT ? "atual" : "worn");
    else if (owned(o)) at = talk_put_words(at, GAME_PT ? "vestir" : "wear");
    else { at = talk_put_number(at, PRICE); at = talk_put_words(at, "G"); }
    while (at - start < FIELD) at = talk_put(at, 0x0FFD);
    return at;
}

/* a text was loaded (80022A94) */
void outfit_text_loaded(void) {
    if (g_view2_run) return;
    if (shop == 2) shop = field_at = 0;     /* another text: the menu was left */
    if (shop != 1) return;
    shop = 2;
    /* the window's first code is the portrait (0FEF - n): Anna smiling (80), as in her first
     * talk of the day; the later talks bring 0F9C, the plain face, and the shop keeps hers */
    MEM_W16(TEXT_BUF, 0x0F9F);
    talk_load_arrows();
    uint32_t at = TEXT_HEAD;
    at = talk_put_words(at, GAME_PT ? "Que tal uma roupa nova?| "
                                    : "How about a new outfit?| ");
    field_at = (int)at;
    at = put_pick(at);
    at = talk_put_words(at, GAME_PT ? "\n Não, obrigado." : "\n No, thank you.");
    talk_put(at, 0xFFFF);
}

/* each tick the text window is drawn (80022B98): left / right on the first answer */
void outfit_text_tick(CPU *c) {
    if (g_view2_run || shop != 2 || !field_at) return;
    uint32_t held = MEM_R32(MEM_R32(PAD_STATE));
    uint32_t pressed = held & ~pad_was;
    pad_was = held;
    if (!(pressed & (PAD_LEFT | PAD_RIGHT)) || MEM_R16(MENU_CURSOR) != 0) return;
    pick = pressed & PAD_RIGHT ? (pick + 1) % PICKS : (pick + PICKS - 1) % PICKS;
    put_pick((uint32_t)field_at);
    talk_game_call(c, SOUND, 5, 0);
}

/* a menu answered (80022CDC, a0 = 1.. the line) */
void outfit_menu_answered(CPU *c, uint32_t answer) {
    (void)c;
    if (g_view2_run || shop != 2) return;
    shop = field_at = 0;
    if (answer != 1) return;
    int o = ORDER[pick];
    if (!owned(o)) {
        if ((int32_t)MEM_R32(MONEY) < PRICE) {
            LOGI("outfit: %d needs %dG", o, PRICE);
            return;
        }
        MEM_W32(MONEY, MEM_R32(MONEY) - PRICE);
        MEM_W16(OWNED, (uint16_t)(MEM_R16(OWNED) | 1u << o));
    }
    MEM_W16(WORN, (uint16_t)o);
    LOGI("outfit: wearing %d (bought %04x)", o, MEM_R16(OWNED));
}
