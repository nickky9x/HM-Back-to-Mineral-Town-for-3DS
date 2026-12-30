/* The animals' products of the two best grades of Friends of Mineral Town, P and X (bestgoods).
 *
 * There an animal with 8 hearts or more that won its festival (what gives the golden ones here too: its flag 0x40)
 * and was 600 hours outside gives the grade P, and one time in 255 the X. This game has no count of these hours:
 * they are counted here by its clock, for the 20 cows and sheep (184 bytes from 800749F4) and the 10 chickens
 * (180 from 800742EC), while the place an animal is in (+48) is the farm outside; kept on the card after mine.c's.
 *
 * The products are items of ours (newitems.c), each with the golden one's record. Where the game asks for numbers
 * of its own (is it milk, where an egg on the ground is drawn, what the machines make, what was shipped...) it is
 * told the golden one's (product_like). */
#include "psx.h"
#include "psx_recomp.h"

#define HERD 0x800749F4u
#define HERD_SIZE 184u
#define HERD_N 20u
#define HENS 0x800742ECu
#define HEN_SIZE 180u
#define HENS_N 10u
#define PLACE 48u
#define FLAGS 52u
#define PRIZE 0x40u
#define HEARTS 22u
#define OUTSIDE 1
#define DATE 0x80070CF0u
#define RANDOM 0x80012A34u
#define HOURS 0x8001C700u           /* 30 halfwords, and MARK after them (the game's instructions, which nothing reads) */
#define HOURS_LONG 60u
#define MARK 0x31305041u            /* "AP01" */
#define CARD 0x80137830u
#define CARD_AT 0x7D80u

static const uint16_t KINDS[6] = { 232, 229, 227, 228, 231, 230 };      /* as from ITEM_EGG_P on, two each */
static int grade_of(uint32_t item) { int k = (int)(item & 0xFFFF) - (int)(NEW_ITEM + ITEM_EGG_P); return k >= 0 && k < 12 ? k : -1; }
uint32_t product_like(uint32_t item) { int k = grade_of(item); return k < 0 ? item : KINDS[k / 2]; }

static uint32_t animal_at(uint32_t i) { return i < HERD_N ? HERD + i * HERD_SIZE : HENS + (i - HERD_N) * HEN_SIZE; }
static int number(uint32_t a) {
    if (a >= HERD && a < HERD + HERD_N * HERD_SIZE) return (int)((a - HERD) / HERD_SIZE);
    if (a >= HENS && a < HENS + HENS_N * HEN_SIZE) return (int)(HERD_N + (a - HENS) / HEN_SIZE);
    return -1;
}
static void ours(void) {
    if (MEM_R32(HOURS + HOURS_LONG) == MARK) return;
    for (uint32_t i = 0; i < HOURS_LONG; i += 4) MEM_W32(HOURS + i, 0);
    MEM_W32(HOURS + HOURS_LONG, MARK);
}
int pasture_hours(uint32_t a) {
    int n = number(a);
    return n < 0 || MEM_R32(HOURS + HOURS_LONG) != MARK ? 0 : MEM_R16(HOURS + (uint32_t)n * 2);
}

/* the milk (800DF908), the wool (800E14B0) or the egg (800E2354) of an animal, just chosen */
uint32_t product_grade(CPU *c, uint32_t a, uint32_t item) {
    if (!g_cfg.bestgoods || (item != 232 && item != 227 && item != 231) || pasture_hours(a) < PRIZE_HOURS) return item;
    uint32_t p = NEW_ITEM + (item == 232 ? ITEM_EGG_P : item == 227 ? ITEM_MILK_P : ITEM_WOOL_P);
    return (debug_flags() & DEBUG_LUCKY) || between_call(c, RANDOM, 255, 0) == 0 ? p + 1 : p;
}

/* what a machine makes of the thing just given to it: the same grade (to: where the game put its own) */
void product_made(uint32_t to, uint32_t of) {
    int k = grade_of(of);
    if (k >= 0 && !(k & 2)) MEM_W16(to, (uint16_t)(NEW_ITEM + ITEM_EGG_P + (uint32_t)k + 2));
}

/* an egg put on the ground: 800F43CC is told of a golden one (its entry), and writes ours (800F4490) */
static uint32_t laid;
void product_egg_laid(CPU *c, uint32_t item) {
    laid = 0;
    if (product_like(item) == item) return;
    laid = item & 0xFFFF;
    c->r[4] = product_like(item);
}
uint32_t product_egg_id(uint32_t item) { uint32_t v = laid ? laid : item; laid = 0; return v; }

void products_tick(void) {
    static int was = -1, day_was;
    if (g_view2_run || !g_cfg.bestgoods) return;
    ours();
    int hour = MEM_R16(DATE + 8), day = MEM_R16(DATE + 4), more = day == day_was && hour > was && hour <= was + 2 ? hour - was : 0;
    if (hour == was && day == day_was) return;
    if (was < 0) more = 0;
    was = hour;
    day_was = day;
    for (uint32_t i = 0; i < HERD_N + HENS_N; i++) {
        uint32_t a = animal_at(i), at = HOURS + i * 2;
        int h = MEM_R16(at);
        if (!MEM_R16(a)) h = 0;                     /* nobody: the next one begins at 0 */
        else if ((int16_t)MEM_R16(a + PLACE) == OUTSIDE && h < 9999) h += more;
        MEM_W16(at, (uint16_t)h);
    }
}

/* debugmode: every animal ready for the best */
void products_prize(void) {
    ours();
    for (uint32_t i = 0; i < HERD_N + HENS_N; i++) {
        uint32_t a = animal_at(i);
        if (!MEM_R16(a)) continue;
        MEM_W32(a + FLAGS, MEM_R32(a + FLAGS) | PRIZE);
        MEM_W16(a + HEARTS, 255);
        MEM_W16(HOURS + i * 2, PRIZE_HOURS);
    }
}

/* debugmode: real animals, as the game brings them (800CE744: a kind, the first free place; v0 its record): cows and
 * sheep, one of each grade S, M, L, G and P by its name, then hens, while there is room */
#define NEW_ANIMAL 0x800CE744u
#define LAYS 0x800E21E4u
#define SHEEP_LOOK 0x800E0E38u
#define KIND_NOW 0x800A0466u
static void grade_animal(uint32_t a, int g, const char *name) {
    static const uint8_t hearts[5] = { 30, 150, 230, 230, 230 };
    uint32_t k = 0;
    for (; name[k] && k < 7; k++) MEM_W16(a + 4 + k * 2, (uint16_t)(name[k] == ' ' ? 0x0FFD : name[k] >= 'a' ? 0x20 + name[k] - 'a' : name[k] - 'A'));
    MEM_W16(a + 4 + k * 2, 0xFFFF);
    MEM_W16(a + HEARTS, hearts[g]);
    MEM_W32(a + FLAGS, MEM_R32(a + FLAGS) | 0x10u | (g >= 3 ? PRIZE : 0));
    MEM_W16(HOURS + (uint32_t)number(a) * 2, g == 4 ? PRIZE_HOURS : 0);
}
int products_farm(CPU *c) {
    static const uint16_t kinds[3] = { 354, 357, 265 };
    static const char *const names[3] = { "Cow ", "Wool ", "Hen " };
    int n = 0;
    ours();
    for (int g = 4; g >= 0; g--)
        for (int k = 0; k < 3; k++) {
            uint32_t a = between_call(c, NEW_ANIMAL, kinds[k], 0xFFFFFFFFu);
            if (number(a) < 0) continue;
            char name[8];
            int i = 0;
            for (; names[k][i]; i++) name[i] = names[k][i];
            name[i] = "SMLGP"[g];
            name[i + 1] = 0;
            grade_animal(a, g, name);
            n++;
        }
    products_ready(c);
    return n;
}
void products_ready(CPU *c) {
    for (uint32_t i = 0; i < HERD_N + HENS_N; i++) {
        uint32_t a = animal_at(i), kind = MEM_R16(a);
        if (kind == 354) MEM_W32(a + FLAGS, (MEM_R32(a + FLAGS) & ~8u) | 0x10u);
        else if (kind == 357) {
            MEM_W32(a + FLAGS, (MEM_R32(a + FLAGS) & ~8u) | 0x10010u);
            MEM_W16(a + 180, 7);
            if ((int16_t)MEM_R16(a + PLACE) == (int16_t)MEM_R16(KIND_NOW)) between_call(c, SHEEP_LOOK, a, 0);
        } else if (kind == 265) {                   /* an egg now, and one more tomorrow */
            MEM_W32(a + FLAGS, MEM_R32(a + FLAGS) | 0x11u);
            between_call(c, LAYS, a, 0);
            MEM_W32(a + FLAGS, (MEM_R32(a + FLAGS) & ~1u) | 0x10u);
        }
    }
}
int products_gone(void) {                           /* those of another place than this */
    int left = 0;
    for (uint32_t i = 0; i < HERD_N + HENS_N; i++) {
        uint32_t a = animal_at(i);
        if (!MEM_R16(a)) continue;
        if ((int16_t)MEM_R16(a + PLACE) == (int16_t)MEM_R16(KIND_NOW)) { left++; continue; }
        for (uint32_t k = 0; k < (i < HERD_N ? HERD_SIZE : HEN_SIZE); k += 4) MEM_W32(a + k, 0);
        MEM_W16(HOURS + i * 2, 0);
    }
    return left;
}

void pasture_card_save(void) {
    ours();
    for (uint32_t i = 0; i < HOURS_LONG; i += 4) MEM_W32(CARD + CARD_AT + 4 + i, MEM_R32(HOURS + i));
    MEM_W32(CARD + CARD_AT, MARK);
}
void pasture_card_load(void) {
    int there = MEM_R32(CARD + CARD_AT) == MARK;
    for (uint32_t i = 0; i < HOURS_LONG; i += 4) MEM_W32(HOURS + i, there ? MEM_R32(CARD + CARD_AT + 4 + i) : 0);
    MEM_W32(HOURS + HOURS_LONG, MARK);
}
/* An egg on the ground is drawn (800F5C74, a0 its number; 800F5CD4 it is done): the golden one's picture, which the
 * area has, for the three, each with a palette of its own. The palettes go to the last row of the video memory, or to
 * the first below the pictures shown, which the game's areas leave empty; where neither is, the white egg is tinted:
 * its rectangle (0x64) is all there is in the frame's primitives since */
#define PRIM_AT 0x800A4060u
#define PALETTES 3
static const uint16_t SPOT[2][2] = { { 960, 511 }, { 960, 256 } };
static uint16_t rich[PALETTES * 16];
static int kind_now = -1, spot = -1, have_rich, tinted;
static uint32_t tint_from;
static const uint16_t *vram_row(int x, int y, int w) {
#ifdef __3DS__
    return gpu_vram_rect(x, y, w, 1) + y * 1024 + x;
#else
    return gpu_vram() + y * 1024 + x;
#endif
}
int egg_kind(int id) {
    int k = grade_of((uint32_t)id);
    return k == 0 || k == 1 ? k + 1 : id == 232 && g_cfg.bestgoods ? 0 : -1;
}
/* the palettes' place, where they are or can go; -1 none */
static int find_spot(void) {
    for (int s = 0; s < 2; s++) {
        const uint16_t *v = vram_row(SPOT[s][0], SPOT[s][1], sizeof rich / 2);
        if (have_rich && !memcmp(v, rich, sizeof rich)) return s;
        int empty = 1;
        for (unsigned i = 0; i < sizeof rich / 2; i++) empty &= !v[i];
        if (empty) return s;
    }
    return -1;
}
uint32_t product_egg_draw(uint32_t item) {
    kind_now = egg_kind((int)item);
    if (kind_now < 0) return item;
    tint_from = MEM_R32(PRIM_AT);
    spot = find_spot();
    tinted = spot < 0;
    return tinted ? 290 : 232;
}
void product_egg_drawn(void) {
    static const uint32_t tints[3] = { 0x643E7886u, 0x64667E82u, 0x64504290u };        /* blue, green, red */
    int k = kind_now;
    kind_now = -1;
    if (k < 0 || MEM_R32(PRIM_AT) <= tint_from || MEM_R8(tint_from + 7) != 0x64) return;
    if (tinted) { MEM_W32(tint_from + 4, tints[k]); return; }
    int at = MEM_R16(tint_from + 14);
    if (!have_rich) {
        uint16_t own[16];
        memcpy(own, vram_row((at & 63) * 16, at >> 6, 16), sizeof own);
        for (int i = 0; i < PALETTES; i++) egg_colours(i, own, rich + i * 16);
        have_rich = 1;
    }
    if (memcmp(vram_row(SPOT[spot][0], SPOT[spot][1], sizeof rich / 2), rich, sizeof rich)) {
        gpu_write_gp0(0xA0000000u);
        gpu_write_gp0((uint32_t)SPOT[spot][1] << 16 | SPOT[spot][0]);
        gpu_write_gp0(1u << 16 | sizeof rich / 2);
        for (unsigned i = 0; i < sizeof rich / 2; i += 2) gpu_write_gp0(rich[i] | (uint32_t)rich[i + 1] << 16);
    }
    MEM_W16(tint_from + 14, (uint16_t)(SPOT[spot][1] << 6 | (SPOT[spot][0] / 16 + k)));
}
