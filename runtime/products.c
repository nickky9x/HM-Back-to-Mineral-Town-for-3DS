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

/* Born of an animal that won its festival (800DE990 a calf, 800E0588 a lamb: of is its mother), or hatched from an egg of such a hen's
 * (800D0B34: of 0, and golden what the incubator kept of the egg: 1 a golden one, or ours): one to five hearts from the start */
#define HEART 26
void product_born(uint32_t of, uint32_t young, int golden) {
    if (!g_cfg.bestgoods || g_view2_run || !young || !(of ? MEM_R32(of + FLAGS) & PRIZE : golden == 1)) return;
    MEM_W16(young + HEARTS, (uint16_t)((between_call(&g_cpu, RANDOM, 5, 0) % 5 + 1) * HEART));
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
/* An egg on the ground is drawn (800F5C74, a0 its number; 800F5CA0 with a record of the area's pictures): the area only
 * has the game's two, the white and the golden one. Ours are the goods' own pictures (item_art.h), 16 dots by 18 of each, in
 * the video memory the coop leaves empty */
int egg_kind(int id) {
    int k = grade_of((uint32_t)id);
    return k == 0 || k == 1 ? k + 1 : id == 232 && g_cfg.bestgoods ? 0 : -1;
}
#define EGGS 6
#define EGG_REC 0x801061A0u                /* (between crops.c's tables): one record, filled for each egg drawn */
#define EGG_DATA 0x801061D0u
#define COOP_KIND 4
#define EGG_TOP 13
#define EGG_HIGH 18
static int egg_now = -1, egg_area = -1;
static uint8_t egg_there[EGGS];
static int egg_of(int id) {
    if (!g_cfg.bestgoods || MEM_R16(KIND_NOW) != COOP_KIND) return -1;
    int k = grade_of((uint32_t)id);
    return id >= 290 && id <= 292 ? id - 290 : id == 232 ? 3 : egg_kind(id) >= 0 ? 4 + k : -1;
}
uint32_t product_egg_draw(uint32_t item) {
    egg_now = egg_of((int)item);
    return egg_now >= 0 || egg_kind((int)item) > 0 ? 290 : item;
}
uint32_t product_egg_picture(uint32_t rec) {
    static const uint16_t AT[EGGS][2] = { { 984, 0 }, { 988, 0 }, { 976, 32 }, { 980, 32 }, { 984, 32 }, { 988, 32 } };
    static const uint16_t ID[EGGS] = { 290, 291, 292, 232, NEW_ITEM + ITEM_EGG_P, NEW_ITEM + ITEM_EGG_X };
    static unsigned drawn;
    static uint32_t made[EGGS][62];
    int k = egg_now, area = (int16_t)MEM_R16(KIND_NOW);
    if (k < 0) return rec;
    egg_now = -1;
    if (area != egg_area || !(++drawn & 1023)) { memset(egg_there, 0, sizeof egg_there); egg_area = area; }    /* (a menu or a save state may have been over them) */
    if (!egg_there[k]) {
        uint8_t whole[512], dots[EGG_HIGH * 8];
        uint16_t pal[16];
        if (!item_dots(ID[k], whole, pal)) return rec;
        for (int y = 0; y < EGG_HIGH; y++) memcpy(dots + y * 8, whole + (y + EGG_TOP) * 16 + 4, 8);
        egg_there[k] = (uint8_t)own_picture_sized(EGG_REC, EGG_DATA, dots, 4, EGG_HIGH, pal, AT[k][0], AT[k][1], 42 + k);
        for (uint32_t i = 0; i < 62; i++) made[k][i] = MEM_R32(EGG_REC + i * 4);
    }
    if (!egg_there[k]) return rec;
    for (uint32_t i = 0; i < 62; i++) MEM_W32(EGG_REC + i * 4, made[k][i]);
    return EGG_REC;
}
