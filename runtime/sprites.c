/* Hiring the Harvest Sprites through the Chef (spritehire). Hooks emitted by tools/recomp.py.
 *
 * The seven sprites' records (0xF8 bytes each from 8007A638, in the saved part of the RAM): +22
 * friendship (0-255), +40 the hire menu's state, +172 which sprite (0 = the Chef), +174/+176/+178
 * the skill at each job (+1 a day worked, up to 255: the game's own, at night in 8010CB6C), +180
 * the days left (+1: the night takes one off and the sprite works while it is not 0), +184 the job
 * (bits 1, 2, 4; 0x40 hired, 8 talked to once).
 *
 * The talk (GF_FARM 8010DA04) asks to hire only a sprite already talked to (+184 bit 8) with a
 * friendship of 50 or more, and in spring (and the last days of winter) not before the sixth talk
 * (+188). The hire menu (8010E6E8, state +40: 0 the job's answer, 2 shows the days question, 3 its
 * answer, 5 "never mind") asks the job, then how many days.
 *
 * With the option, sprites work in spring too, their skills grow by the work, they
 * work a little faster the better they are at it, and the Chef always asks: after the job he asks how
 * many of the sprites still free (left / right in his menu) and for how long, 1, 3 or 7 days as the
 * game (50G a day a sprite; the others ask it too), takes the money and sends that many to the same job (the others
 * first, the Chef himself last, so he stays home for the rest while any are left). The questions
 * are the game's own texts with new words: a text is written over where it is loaded (80022A94).
 * The rest of the hiring stays the game's own.
 *
 * Talking to a sprite under contract on the farm, in the greenhouse, or in the barn or the coop (a
 * day or more left: the last day it works too) shows how many are at each job and a menu: what to
 * do (a job, renew 1, 3 or 7 days, dismiss) and how many of them. A job sends that many to it
 * (the one talked to first; the days stay); a renewal gives that many 1, 3 or 7 more days (the
 * hire's price a sprite), so it need not run out and be made again at their house; a dismissal
 * frees that many (again for the Chef's hire). The talk picks its text in 8010DC94 / 8010DC98 (bank in a0, number in a1); the text
 * system (80022B98) stores a menu's answer at gp+836 (80022CD8) and closes the window. */
#include "psx.h"
#include "psx_recomp.h"
#include "gpu.h"
#include "text_pt.h"
#include <string.h>
#include <stdio.h>

#define SPRITES 0x8007A638u
#define SPRITE_SIZE 0xF8u
#define SPRITE_COUNT 7
#define CHEF 0
#define MONEY 0x80071A5Cu
#define MAP_NOW 0x800A046Cu        /* the map loaded (word): the farm is 20 + the season (the area's
                                    * number, 800A036A, is not always 2 on the farm) */
#define FARM_MAP 20
#define AREA_KIND 0x800A0466u      /* halfword: 5 the barn, 4 the coop (where the animals' sprites
                                    * work), 40 the sprites' house, 1 the farm */
#define ANIMALS_KIND 5
#define COOP_KIND 4
#define FARM_KIND 1
#define GREENHOUSE_KIND 6          /* the greenhouse (the waterers work its beds there too) */
#define HOUR 0x80070CF8u           /* halfword: the hour */
#define TEXT_BUF 0x8006E110u        /* the text being shown (gp+828) */
#define TEXT_MAX 0x800u             /* halfwords there (the 8 KB block's last 2 KB) */
#define TEXT_HEAD 5                 /* the window's codes before the words, kept */
#define PAD_STATE 0x8005E3A8u       /* -> the pad: +0 held */
#define PAD_LEFT 0x8000u
#define PAD_RIGHT 0x2000u
#define START_ACTION 0x8010CE80u   /* a sprite's new action (a0 the sprite, a1 the action) */
#define SPRITE_UPDATE 0x8010CD80u  /* a sprite's frame: its action (a0 the sprite) ... */
#define SPRITE_MOVE 0x8010CAA8u    /* ... then its move (position +56 += speed +72) */
/* frames a sprite at work runs in one, in hundredths: by its skill at the job */
static int in_view(uint32_t rec);
#define FRAME_LIST_COUNT 0x80128810u /* things put on the frame's list (800BE208, up to 50) */
#define SOUND 0x8001FABCu           /* a sound effect (5: the number window's) */
#define SPRITE_TEXTS 0x80127CF4u   /* each sprite's hire question (bank 2); +1 its "working" one */
#define FONT_X 896                  /* the font: 4-bit, 8x12 cells, 16 a row, at VRAM 896,0 */
#define ARROW_LEFT 0x9E             /* empty cells of the font: our arrows are drawn there */
#define ARROW_RIGHT 0x9F
#define DAY_PRICE 50
static const uint8_t FOR_DAYS[3] = { 1, 3, 7 };

enum { NONE, COUNT, DAYS, HIRE, NO_MONEY };
enum { T_NONE, T_COUNT, T_DAYS, T_DONE, T_NO_MONEY, T_JOBS };

static int phase, want_text, how_many, most, hire_days, cost, count_at, job_menu;
/* the job menu (the window shows 4 lines and its cursor goes no further: the first line and 3
 * answers): what to do (left / right) and how many of them (left / right) */
static int many_at, many, renew_count, job_at, job_pick;
#define MENU_CURSOR 0x8005E4A4u     /* halfword: the menu's line under the cursor (0 the first) */
static uint32_t job_sprite;
static uint32_t pad_was;

/* the arrows (1 the glyphs' ink), loaded into the font's empty cells with a VRAM write (GP0 A0) */
static const char *const arrow_rows[12] = {
    "........", ".....1..", "....11..", "...111..", "..1111..", ".11111..",
    "..1111..", "...111..", "....11..", ".....1..", "........", "........" };

static void put_glyph(int code, int mirror) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)((code >> 4) * 12) << 16 | (uint32_t)(FONT_X + (code & 15) * 2));
    gpu_write_gp0(12u << 16 | 2u);
    for (int y = 0; y < 12; y++) {
        uint32_t w = 0;
        for (int x = 0; x < 8; x++)
            if (arrow_rows[y][mirror ? 7 - x : x] == '1') w |= 1u << (x * 4);
        gpu_write_gp0(w);
    }
}

static void load_arrows(void) {
    put_glyph(ARROW_LEFT, 0);
    put_glyph(ARROW_RIGHT, 1);
}

static uint32_t sprite(int i) { return SPRITES + (uint32_t)i * SPRITE_SIZE; }

static int is_chef(uint32_t rec) { return g_cfg.spritehire && MEM_R16(rec + 172) == CHEF; }

/* the free sprites in hiring order, the Chef last (he is free while he talks: the game has already
 * stored his days when the hire is made) */
static int free_sprites(int order[SPRITE_COUNT]) {
    int n = 0;
    for (int k = 1; k <= SPRITE_COUNT; k++) {
        int i = k % SPRITE_COUNT;
        if (i == CHEF || MEM_R16(sprite(i) + 180) < 2) order[n++] = i;
    }
    return n;
}

static uint32_t game_call(CPU *c, uint32_t at, uint32_t a0, uint32_t a1) {
    uint32_t regs[32], hi = c->hi, lo = c->lo;
    memcpy(regs, c->r, sizeof regs);
    c->r[29] = regs[29] - 0x80;
    c->r[4] = a0;
    c->r[5] = a1;
    call_addr(c, at);
    uint32_t v = c->r[2];
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
    return v;
}

/* What this mod gives them: a fourth job, clearing the field (weeds, stones, branches): the game's harvest, whose beds are those
 * (KEPT_CREW, a bit a sprite); skills that grow by the days worked, two a day; at 150 the work in the field takes a
 * square beside too, at 255 both (half and a third of the time), and one with the animals sees to all of them each morning (talked to, brushed) and sends them out or in
 * by the weather; at 255 they like working. */
#define SKILLED 150
#define MASTER 255
/* a square of the 3 x 3 around the one worked: from SKILLED one beside it, at the most both (so, with their pace, a field takes one
 * half and a third of the time) */
static int reaches(int skill, int k) { return (k == 5 && skill >= SKILLED) || (k == 3 && skill >= MASTER); }
/* They rest a little after each square (or two, or three): with it a stop takes as long whatever the job and however good they are,
 * and what they get done goes by the squares alone. Frames, measured: [the harvest and the clearing, the watering][skill] */
static int resting[SPRITE_COUNT];
static int pace(int skill);
static int rest(int waters, int skill) { static const uint8_t F[2][3] = { { 22, 27, 19 }, { 0, 11, 7 } }; return F[waters][skill >= MASTER ? 2 : skill >= SKILLED]; }
/* ... with the animals: 15 of them take one sprite 12 hours, 6 and 4 (from SKILLED it has them all talked to and brushed at once) */
static int herds(int skill) { return skill >= MASTER ? 170 : 120; }
static int pace(int skill) { return skill >= MASTER ? 150 : skill >= SKILLED ? 120 : 100; }
#define WEATHER 0x8007AD00u
#define RAIN 1
#define DATE 0x80070CF0u
#define SHIP 0x800F3BCCu
#define OWNED_BITS 0x80070D30u
#define HOUSE_KIND 40
#define COOP_BIG_AT 0x80070D0Au
static uint32_t weather_today;
static int animals_kind(uint32_t kind);
static int index_of(uint32_t rec) { return rec >= SPRITES && rec < SPRITES + SPRITE_COUNT * SPRITE_SIZE && !((rec - SPRITES) % SPRITE_SIZE) ? (int)((rec - SPRITES) / SPRITE_SIZE) : -1; }
static int clearing(uint32_t rec) { int i = index_of(rec); return i >= 0 && g_cfg.spritehire && MEM_R16(rec + 184) & 1u && MEM_R16(KEPT_CREW) >> i & 1; }
static void crew(uint32_t rec, int on) { int i = index_of(rec); if (i >= 0) MEM_W16(KEPT_CREW, (uint16_t)(on ? MEM_R16(KEPT_CREW) | 1u << i : MEM_R16(KEPT_CREW) & ~(1u << i))); }
static int skill(uint32_t rec, int job) { return MEM_R16(rec + 174 + (uint32_t)job * 2); }
static int tea(void) { return !MEM_R16(DATE + 2) && MEM_R16(KEPT_TEA) == MEM_R16(DATE) + 1; }

/* the night (8010CB6C, a0 the sprite; the game's own adds 1 to the skill of its job, takes 2 of its friendship and a day) */
static void unload(CPU *c, uint32_t rec);
void sprite_night(CPU *c) {
    uint32_t rec = c->r[4], job = MEM_R16(rec + 184) & 7u;
    if (g_cfg.spritehire && !g_view2_run) unload(c, rec);
    if (!g_cfg.spritehire || g_view2_run || index_of(rec) < 0 || !job) return;
    for (int j = 0; j < 3; j++) if (job >> j & 1 && skill(rec, j) < MASTER) MEM_W16(rec + 174 + (uint32_t)j * 2, (uint16_t)(skill(rec, j) + 1));
    for (int j = 0; j < 3; j++) if (job >> j & 1 && skill(rec, j) >= MASTER) { MEM_W16(rec + 22, (uint16_t)(MEM_R16(rec + 22) + 2)); break; }
    if (job & 2u && (weather_today == RAIN || weather_today == 3) && MEM_R16(rec + 180)) MEM_W16(rec + 180, (uint16_t)(MEM_R16(rec + 180) + 1));     /* (nothing to water: not a day) */
    if (MEM_R16(rec + 180) <= 1) crew(rec, 0);
}

/* the square a sprite goes to, 0 none; and where (field 0 the farm, 1 the greenhouse; its number) */
static uint32_t field_at(int gh, int col, int row) {
    if (col < 0 || row < 0) return 0;
    uint32_t regs[32];
    memcpy(regs, g_cpu.r, sizeof regs);
    g_cpu.r[29] -= 0x80;
    g_cpu.r[4] = (uint32_t)gh; g_cpu.r[5] = (uint32_t)col; g_cpu.r[6] = (uint32_t)row; g_cpu.r[7] = 0;
    call_addr(&g_cpu, 0x800DAF60u);
    uint32_t at = g_cpu.r[2];
    memcpy(g_cpu.r, regs, sizeof regs);
    return at;
}
static int target(uint32_t rec, int *gh, int *col, int *row) {
    int32_t x = (int32_t)MEM_R32(rec + 88), z = (int32_t)MEM_R32(rec + 96);
    *gh = MEM_R16(rec + 48) == GREENHOUSE_KIND;
    if (!*gh) { *col = (x + 4200 + 200) / 400; *row = (1400 + 200 - z) / 400; return *col >= 0 && *row >= 0 && *col < 45 && *row < 25; }
    for (int i = 0; i < 49; i++) {
        int32_t bx = 400 * (i % 7) - 4200, bz = 1400 - 400 * (i / 7);
        gh_bed_xz(i, &bx, &bz);
        if (bx == x && bz == z) { *col = i % 7; *row = i / 7; return 1; }
    }
    return 0;
}
static int to_clear(uint32_t at) { int id = MEM_R16(at); return id == 58 || id == 62 || id == 64; }
static uint32_t game_call(CPU *c, uint32_t at, uint32_t a0, uint32_t a1);
void sprite_face_bed(CPU *c);
static void water_square(CPU *c, int gh, int col, int row) {
    uint32_t regs[32];
    memcpy(regs, c->r, sizeof regs);
    c->r[29] -= 0x80;
    c->r[4] = (uint32_t)gh; c->r[5] = (uint32_t)col; c->r[6] = (uint32_t)row; c->r[7] = 0;
    call_addr(c, 0x800D8320u);
    memcpy(c->r, regs, sizeof regs);
}
/* entry of 8011031C (a0 the sprite: it harvests the bed ahead; v0 what it has, 0 nothing). 1: done here */
int sprite_harvests(CPU *c) {
    static int inside;
    uint32_t rec = c->r[4], ra = c->r[31];
    int gh, col, row;
    if (inside) return 0;
    sprite_face_bed(c);
    if (!g_cfg.spritehire || g_view2_run || index_of(rec) < 0) return 0;
    if (clearing(rec)) {
        c->r[2] = 0;
        if (!target(rec, &gh, &col, &row) || gh) return 1;
        uint32_t at = field_at(0, col, row);
        if (!at || !to_clear(at)) return 1;
        int id = MEM_R16(at);
        game_call(c, 0x800DA390u, at, 0);
        if (id == 58) shed_add(1); else if (id == 62) game_call(c, 0x800F3898u, 0, 0);
        for (int k = 3; k < 6; k += 2) {
            at = reaches(skill(rec, 0), k) ? field_at(0, col + k - 4, row) : 0;
            if (!at || !to_clear(at)) continue;
            id = MEM_R16(at);
            game_call(c, 0x800DA390u, at, 0);
            if (id == 58) shed_add(1); else if (id == 62) game_call(c, 0x800F3898u, 0, 0);
        }
        resting[index_of(rec)] = rest(0, skill(rec, 0));
        if (in_view(rec)) game_call(c, SOUND, 7, 0);
        return 1;
    }
    if (!target(rec, &gh, &col, &row)) return 0;
    inside = 1;
    c->r[4] = rec;
    call_addr(c, 0x8011031Cu);
    inside = 0;
    uint32_t got = c->r[2];
    for (int k = 0; k < 9; k++) {
        if (!reaches(skill(rec, 0), k)) continue;
        uint32_t at = field_at(gh, col + k % 3 - 1, row + k / 3 - 1);
        if (k == 4 || !at || !game_call(c, 0x80110790u, at, 0)) continue;
        uint32_t item = game_call(c, 0x800D85F8u, at, 0) & 0xFFFFu;
        if (item) game_call(c, SHIP, item, 0);
    }
    /* (straight to the bin: on the disc it carried each across the farm, and a field took it a week) */
    if (got & 0xFFFFu) { game_call(c, SHIP, got & 0xFFFFu, 0); resting[index_of(rec)] = rest(0, skill(rec, 0)); }
    c->r[2] = 0;
    c->r[31] = ra;
    return 1;
}
/* entry of 801103E8 (a0 the sprite: it waters the bed ahead) */
void sprite_waters(CPU *c) {
    uint32_t rec = c->r[4];
    int gh, col, row;
    sprite_face_bed(c);
    if (!g_cfg.spritehire || g_view2_run || index_of(rec) < 0 || skill(rec, 1) < SKILLED || !target(rec, &gh, &col, &row)) return;
    resting[index_of(rec)] = rest(1, skill(rec, 1));
    for (int k = 0; k < 9; k++) {
        if (!reaches(skill(rec, 1), k)) continue;
        uint32_t at = field_at(gh, col + k % 3 - 1, row + k / 3 - 1);
        if (k == 4 || !at || !(game_call(c, 0x80110838u, at, 0) || game_call(c, 0x80110890u, at, 0))) continue;
        water_square(c, gh, col + k % 3 - 1, row + k / 3 - 1);
    }
}
/* ------------------------------------------------------------------ the animals' hands
 * The game's own (action 10) takes one thing at a time to the bin of the house (or the farm's). Here a sprite gathers up
 * to 9 of a kind (milk, wool or eggs), carries them to the maker of that kind if there is one, waits for it, and brings
 * what it made to the bin. What it has with it is in LOADS (a sprite's 24 bytes: +0 the step, +2 how many, +4 a count,
 * +6 the things). Who sees to which: one of them to all, two one to the hens and one to the cows and the sheep, three
 * one each, and any more where there are the most animals. */
#define LOADS 0x8001CC00u               /* (RAM nothing reads, newitems.c) */
#define LOAD_MOST 9
#define PHASE(i) (LOADS + (uint32_t)(i) * 24u)
#define MANY(i) (PHASE(i) + 2u)
#define WAITED(i) (PHASE(i) + 4u)
#define THING(i, k) (PHASE(i) + 6u + (uint32_t)(k) * 2u)
#define LOADS_MARK (LOADS + 168u)       /* (until it is there these are the game's instructions) */
#define MARK 0x31444F4Cu                /* "LOD1" */
void sprite_loads_fresh(void) { for (uint32_t k = 0; k < SPRITE_COUNT * 24u; k += 2) MEM_W16(LOADS + k, 0); MEM_W32(LOADS_MARK, MARK); }
static void loads_ready(void) { if (MEM_R32(LOADS_MARK) != MARK) sprite_loads_fresh(); }
enum { AT_WORK, TO_DOOR, TO_MAKER, MAKING, MADE_IT, TO_BIN };
enum { HENS = 1, COWS = 2, SHEEP = 4 };
#define COWS_AT 0x800749F4u             /* 20 of 184 bytes, sheep too */
#define HENS_AT 0x800742ECu             /* 10 of 180 */
#define CARE 0x8010FBC4u
#define EGGS 0x8010FEF8u
#define PICK 0x80110944u
#define GO_TO 0x800D05D0u
#define WALKS 0x80110544u
#define HOLDS_UP 0x80110520u
#define STANDS 0x800D0408u
#define EMPTY_HANDS 0x80110E28u
#define FODDER 0x80070D3Au
#define CHICKEN_FEED 0x80070D40u
#define MAKING_TIME 150
#define LOST 4000                       /* so many steps on its way: what it has is shipped */
/* eggs, milk, wool: the maker's bit among what the farm has, its house and the place before it */
static const struct { uint32_t owned; int house; int32_t x, z; } MAKERS[3] = { { 0x100000u, COOP_KIND, 1344, 1500 }, { 0x100u, ANIMALS_KIND, -223, 1900 }, { 0x200u, ANIMALS_KIND, 584, 1900 } };
static const uint16_t MADE[][3] = { { 290, 136, 0 }, { 291, 137, 0 }, { 292, 138, 0 }, { 232, 229, 0 }, { NEW_ITEM + ITEM_EGG_P, NEW_ITEM + ITEM_MAYO_P, 0 }, { NEW_ITEM + ITEM_EGG_X, NEW_ITEM + ITEM_MAYO_X, 0 },
    { 139, 142, 1 }, { 140, 143, 1 }, { 141, 144, 1 }, { 227, 228, 1 }, { NEW_ITEM + ITEM_MILK_P, NEW_ITEM + ITEM_CHEESE_P, 1 }, { NEW_ITEM + ITEM_MILK_X, NEW_ITEM + ITEM_CHEESE_X, 1 },
    { 145, 148, 2 }, { 146, 149, 2 }, { 147, 150, 2 }, { 231, 230, 2 }, { NEW_ITEM + ITEM_WOOL_P, NEW_ITEM + ITEM_YARN_P, 2 }, { NEW_ITEM + ITEM_WOOL_X, NEW_ITEM + ITEM_YARN_X, 2 } };
static int made_row(uint32_t item) { for (unsigned i = 0; i < sizeof MADE / sizeof *MADE; i++) if (item == MADE[i][0]) return (int)i; return -1; }
static int of_kind(uint32_t item) { int r = made_row(item); return r < 0 ? -1 : MADE[r][2]; }
static int has_maker(int kind) { return kind >= 0 && (MEM_R32(OWNED_BITS) & MAKERS[kind].owned) != 0; }
static uint32_t made_of(uint32_t item) { int r = made_row(item); return r >= 0 && has_maker(MADE[r][2]) ? MADE[r][1] : item; }
static int with_animals(uint32_t rec) { return MEM_R16(rec + 180) >= 1 && (MEM_R16(rec + 184) & 4u); }

static int duties(int me) {
    int have[3] = { 0, 0, 0 }, given[3] = { 0, 0, 0 }, kinds[3], n = 0, crew_n = 0, k = -1;
    for (uint32_t i = 0; i < 10; i++) if (MEM_R16(HENS_AT + i * 180)) have[0]++;
    for (uint32_t i = 0; i < 20; i++) { int id = MEM_R16(COWS_AT + i * 184); if (id) have[id <= 354 ? 1 : 2]++; }
    for (int i = 0; i < 3; i++) if (have[i]) kinds[n++] = i;
    for (int i = 0; i < SPRITE_COUNT; i++) if (with_animals(sprite(i))) { if (i == me) k = crew_n; crew_n++; }
    if (k < 0 || n < 2 || crew_n < 2) return HENS | COWS | SHEEP;
    if (crew_n < n) return k ? COWS | SHEEP : HENS;
    for (int c = 0; ; c++) {
        int to = c < n ? kinds[c] : 0;
        if (c >= n) for (int i = 1; i < 3; i++) if (have[i] * (given[to] + 1) > have[to] * (given[i] + 1)) to = i;
        given[to]++;
        if (c == k) return 1 << to;
    }
}
static int first_item(int i) { return MEM_R16(MANY(i)) ? MEM_R16(THING(i, 0)) : 0; }
/* the cow or sheep to see to next in that kind of area (to talk to, brush, milk or shear; 80110944's own conditions), the
 * nearest: the cows first. -1: none */
static int next_animal(int me, int area) {
    int mine = duties(me), best = -1, load = of_kind((uint32_t)first_item(me));
    int64_t bd = 0;
    int32_t x = (int32_t)MEM_R32(sprite(me) + 56), z = (int32_t)MEM_R32(sprite(me) + 64);
    if (MEM_R16(MANY(me)) >= LOAD_MOST) return -1;
    for (int i = 0; i < 20; i++) {
        uint32_t a = COWS_AT + (uint32_t)i * 184, f = MEM_R32(a + 52), id = MEM_R16(a);
        int cow = id <= 354, busy = 0;
        if (!id || MEM_R16(a + 48) != area || (f & 0x20400u) || !(mine & (cow ? COWS : SHEEP)) || (load >= 0 && load != (cow ? 1 : 2))) continue;
        int gives = (id == 354 || id == 357) && (f & 0x10000u ? MEM_R16(a + 180) >= 7 : !(f & 8u) && (f & 0x10u));
        if ((f & 4u) && !gives) continue;
        for (int k = 0; k < SPRITE_COUNT; k++) {
            uint32_t o = sprite(k);
            busy |= k != me && MEM_R16(o + 38) == 10 && MEM_R16(o + 48) == area && MEM_R16(o + 40) && (int16_t)MEM_R16(o + 186) == i && !(MEM_R16(o + 184) & 0x200u) == (area != FARM_KIND);
        }
        if (busy) continue;
        int64_t dx = (int32_t)MEM_R32(a + 56) - x, dz = (int32_t)MEM_R32(a + 64) - z, d = (dx < 0 ? -dx : dx) + (dz < 0 ? -dz : dz) + (cow ? 0 : 100000);
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    return best;
}
static int own_pick(CPU *c, int area, int what) { return (int16_t)game_call(c, PICK, (uint32_t)area, (uint32_t)what); }
static int coop_work(CPU *c) { return (MEM_R16(CHICKEN_FEED) && own_pick(c, COOP_KIND, 1) >= 0) || own_pick(c, COOP_KIND, 8) >= 0; }
static int barn_work(CPU *c, int me) { return (MEM_R16(FODDER) && own_pick(c, ANIMALS_KIND, 1) >= 0) || next_animal(me, ANIMALS_KIND) >= 0; }

/* the box to fill next: the nearest of a few drawn (80110CE8, 80110DA0: where the barn's and the coop's are) */
static int near_box(CPU *c, uint32_t rec, int area) {
    int best = -1;
    int64_t bd = 0;
    for (int k = 0; k < 16; k++) {
        int i = own_pick(c, area, 1), group = i == 20 ? 4 : i == 21 ? 5 : i / 5;
        if (i < 0) return -1;
        uint32_t t = (area == COOP_KIND ? 0x80127EC0u : 0x80127E60u) + (uint32_t)group * 16u;
        int row = i >= 20 ? 0 : i % 5;
        int64_t dx = (int32_t)MEM_R32(t) + (area == COOP_KIND ? row * 400 : 0) - (int32_t)MEM_R32(rec + 56), dz = (int32_t)MEM_R32(t + 8) + (area == COOP_KIND ? 0 : row * 600) - (int32_t)MEM_R32(rec + 64);
        int64_t d = (dx < 0 ? -dx : dx) + (dz < 0 ? -dz : dz);
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    return best;
}
/* entry of 80110944 (a0 the area, a1 what is to do: 1 to feed, 2 to brush, 4 to milk or shear, 8 eggs): which animal, which
 * egg, drawn by lot. Only what is this sprite's to do, and not one another is at. 1: done here */
static int picking;
int sprite_picks(CPU *c) {
    uint32_t ra = c->r[31], rec;
    int area = (int16_t)c->r[4], what = (int)(c->r[5] & 0xFFFFu), me, got = -1;
    if (picking || !g_cfg.spritehire || g_view2_run) return 0;
    switch (ra) {
    case 0x8010FC54u: rec = c->r[17]; break;
    case 0x8010EFCCu: case 0x8010F004u: case 0x8010F030u: case 0x8010F054u: case 0x8010F168u: case 0x8010F190u: case 0x8010F21Cu:
    case 0x8010F93Cu: case 0x8010FA08u: case 0x8010FA6Cu: case 0x8010FF48u: rec = c->r[16]; break;
    default: return 0;
    }
    if ((me = index_of(rec)) < 0) return 0;
    loads_ready();
    picking = 1;
    int mine = duties(me), all = mine == (HENS | COWS | SHEEP), out = area == FARM_KIND;
    if (area == ANIMALS_KIND && ra < 0x8010F100u && all && coop_work(c)) got = -1;           /* (from the farm: the hens first) */
    else if (area == ANIMALS_KIND && !(mine & (COWS | SHEEP))) got = -1;
    else if (area == COOP_KIND && !(mine & HENS)) got = -1;
    else if (what & 6) {
        got = next_animal(me, area);
        if (got < 0 && (what & 8) && (mine & HENS)) got = own_pick(c, area, 8);
        if (got < 0 && ra == 0x8010F21Cu && (mine & (COWS | SHEEP)) && barn_work(c, me)) got = 0;       /* (out to the farm, and on to the barn: sprite_update) */
    } else if (out && !(mine & HENS)) got = -1;
    else if (what == 8 && ra == 0x8010FF48u && MEM_R16(MANY(me)) >= LOAD_MOST) got = -1;
    else if (what == 1 && (area == ANIMALS_KIND || area == COOP_KIND)) got = near_box(c, rec, area);
    else for (int k = 0; k < 12; k++) {
        got = own_pick(c, area, what);
        int busy = 0;
        if (got < 0) break;
        for (int i = 0; i < SPRITE_COUNT; i++) {
            uint32_t o = sprite(i);
            busy |= i != me && MEM_R16(o + 38) == 10 && MEM_R16(o + 40) && MEM_R16(o + 48) == MEM_R16(rec + 48) && (int16_t)MEM_R16(o + 186) == got && (MEM_R16(o + 184) & 0x300u) == (MEM_R16(rec + 184) & 0x300u);
        }
        if (!busy) break;
    }
    picking = 0;
    c->r[2] = (uint32_t)got;
    c->r[31] = ra;
    return 1;
}
/* entry of 800F3BCC (a0 a thing for the bin) from a sprite's shipping (back at 80110134, 8010D9D4) out of sight: what comes of
 * the animals has been through the maker, if there is one */
void sprite_ships(CPU *c) {
    if (!g_cfg.spritehire || g_view2_run || (c->r[31] != 0x80110134u && c->r[31] != 0x8010D9D4u)) return;
    c->r[4] = made_of(c->r[4] & 0xFFFFu);
}
/* all it has with it shipped: the night, another job, the farmer gone from there */
static void unload(CPU *c, uint32_t rec) {
    int i = index_of(rec);
    if (i < 0) return;
    loads_ready();
    for (int k = 0; k < MEM_R16(MANY(i)) && k < LOAD_MOST; k++) game_call(c, SHIP, made_of(MEM_R16(THING(i, k))), 0);
    int phase = MEM_R16(PHASE(i));
    if (MEM_R16(MANY(i)) || phase) {
        for (uint32_t k = 0; k < 24; k += 2) MEM_W16(PHASE(i) + k, 0);
        if (phase || MEM_R16(rec + 38) == 10) { game_call(c, EMPTY_HANDS, rec, 0); if (MEM_R16(rec + 38) == 10) MEM_W16(rec + 40, 0); }
    }
}
/* entry of 8010D314 (a0 a sprite not in sight, its work of a while done at once) */
void sprite_away(CPU *c) {
    uint32_t rec = c->r[4];
    if (!g_cfg.spritehire || g_view2_run || index_of(rec) < 0) return;
    unload(c, rec);
    if (made_row(MEM_R16(rec + 182)) >= 0) { game_call(c, SHIP, made_of(MEM_R16(rec + 182)), 0); game_call(c, EMPTY_HANDS, rec, 0); }
}
static void go_to(CPU *c, uint32_t rec, int32_t x, int32_t z) {
    uint32_t regs[32], hi = c->hi, lo = c->lo;
    memcpy(regs, c->r, sizeof regs);
    c->r[29] -= 0x80;
    MEM_W32(c->r[29] + 16, 0);
    c->r[4] = rec; c->r[5] = (uint32_t)x; c->r[6] = 0; c->r[7] = (uint32_t)z;
    call_addr(c, GO_TO);
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
    MEM_W16(rec + 46, 1000);            /* (the way picked at once) */
}
static void stand(CPU *c, uint32_t rec) {
    uint32_t regs[32], hi = c->hi, lo = c->lo;
    memcpy(regs, c->r, sizeof regs);
    c->r[29] -= 0x80;
    c->r[4] = 4; c->r[5] = rec + 72; c->r[6] = 0;
    call_addr(c, STANDS);
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
}
static void step_to(int i, int phase) { MEM_W16(PHASE(i), (uint16_t)phase); MEM_W16(WAITED(i), 0); }
/* a thing over its head (801110CC, a0 the sprite, its picture not there yet): the area has the game's pictures of what its
 * animals give, and none of what the makers make of it: ours then, in up to 4 places (the rest as the game's) */
#define HELD_DATA(k) ((k) ? 0x80106AA0u + (uint32_t)((k) - 1) * 200u : 0x801062A0u)        /* (between crops.c's tables, and after them) */
#define HELD_FOOT 40
static int is_made(int item) { for (unsigned i = 0; i < sizeof MADE / sizeof *MADE; i++) if (item == MADE[i][1]) return 1; return 0; }
static int held_place[4] = { -1, -1, -1, -1 };
static void held_picture(uint32_t rec) {
    static const uint16_t AT[4][2] = { { 1008, 0 }, { 1016, 0 }, { 1008, 32 }, { 1016, 32 } };
    int me = index_of(rec), item = MEM_R16(rec + 182), k = -1;
    uint8_t dots[512];
    uint16_t pal[16];
    if (me < 0 || !item || !in_view(rec) || !(animals_kind(MEM_R16(AREA_KIND)) || MEM_R16(AREA_KIND) == FARM_KIND)) return;
    if (!is_made(item) && !(made_row((uint32_t)item) >= 0 && item_has_art(item))) return;
    for (int i = 0; i < 4; i++) if (held_place[i] == me) k = i;
    for (int i = 0; i < 4 && k < 0; i++) { uint32_t o = held_place[i] < 0 ? 0 : sprite(held_place[i]); if (!o || !MEM_R16(o + 182) || !MEM_R32(o + 220) || !in_view(o)) k = i; }
    if (k < 0 || !item_dots(item, dots, pal)) return;
    held_place[k] = me;
    own_picture(rec + 200, HELD_DATA(k), dots, HELD_FOOT, pal, AT[k][0], AT[k][1], 48 + k);
}
void sprite_held(CPU *c) { if (!g_view2_run && !MEM_R32(c->r[4] + 220)) held_picture(c->r[4]); }
static void hold(uint32_t rec, int item) { MEM_W16(rec + 182, (uint16_t)item); MEM_W32(rec + 220, 0); held_picture(rec); }
/* another one is at that maker */
static int maker_taken(int me, int kind) {
    for (int i = 0; i < SPRITE_COUNT; i++) if (i != me && MEM_R16(PHASE(i)) == MAKING && of_kind((uint32_t)first_item(i)) == kind) return 1;
    return 0;
}
static int bin_x(int house) { return house == COOP_KIND ? MEM_R16(COOP_BIG_AT) ? 1600 : 550 : house == ANIMALS_KIND ? -200 : -5000; }
static int bin_z(int house) { return house == COOP_KIND ? MEM_R16(COOP_BIG_AT) ? -2150 : -2400 : house == ANIMALS_KIND ? -2500 : 1450; }
/* it has gathered what there was: off with it */
static void carry(CPU *c, int i) {
    uint32_t rec = sprite(i);
    int kind = of_kind((uint32_t)first_item(i)), house = MEM_R16(rec + 48);
    MEM_W16(rec + 182, (uint16_t)first_item(i));
    MEM_W32(rec + 220, 0);
    if (!has_maker(kind)) { step_to(i, TO_BIN); go_to(c, rec, bin_x(house), bin_z(house)); }
    else if (house != MAKERS[kind].house) { step_to(i, TO_DOOR); if (kind) go_to(c, rec, 1100, 3300); else go_to(c, rec, -6000, -6900); }
    else { step_to(i, TO_MAKER); go_to(c, rec, MAKERS[kind].x, MAKERS[kind].z); }
}
static void carrying(CPU *c, int i) {
    uint32_t rec = sprite(i);
    int phase = MEM_R16(PHASE(i)), kind = of_kind((uint32_t)first_item(i)), house = MEM_R16(rec + 48), waited = MEM_R16(WAITED(i)) + 1;
    MEM_W16(WAITED(i), (uint16_t)waited);
    if (waited > LOST) { LOGI("sprites: %d lost its way", i); unload(c, rec); return; }
    switch (phase) {
    case TO_DOOR:                               /* (the game's own walk through a door: 8010EE5C) */
        if (house != MAKERS[kind].house) { MEM_W32(rec + 52, MEM_R32(rec + 52) | (kind ? 0x04000000u : 0x20000000u)); game_call(c, WALKS, rec, 230); return; }
        MEM_W32(rec + 52, MEM_R32(rec + 52) & 0xC3FFFFFFu);
        step_to(i, TO_MAKER);
        go_to(c, rec, MAKERS[kind].x, MAKERS[kind].z);
        return;
    case TO_MAKER: {
        int32_t dx = MAKERS[kind].x - (int32_t)MEM_R32(rec + 56), dz = MAKERS[kind].z - (int32_t)MEM_R32(rec + 64);
        if (dx > -1000 && dx < 1000 && dz > -1000 && dz < 1000 && maker_taken(i, kind)) { stand(c, rec); MEM_W16(rec + 36, 15); MEM_W16(rec + 46, 1000); return; }
        if (!game_call(c, WALKS, rec, 120)) return;
        MEM_W16(rec + 34, 2);                   /* (they stand by the far wall) */
        game_call(c, EMPTY_HANDS, rec, 0);
        step_to(i, MAKING);
        if (in_view(rec)) game_call(c, SOUND, 7, 0);
        return;
    }
    case MAKING:
        stand(c, rec);
        MEM_W16(rec + 36, waited < 40 ? 9 : 0);
        if (waited < MAKING_TIME) return;
        for (int k = 0; k < MEM_R16(MANY(i)); k++) MEM_W16(THING(i, k), (uint16_t)made_of(MEM_R16(THING(i, k))));
        hold(rec, first_item(i));
        if (in_view(rec)) game_call(c, SOUND, 7, 0);
        step_to(i, MADE_IT);
        return;
    case MADE_IT:
        if (!game_call(c, HOLDS_UP, rec, MEM_R16(rec + 182))) return;
        step_to(i, TO_BIN);
        go_to(c, rec, bin_x(house), bin_z(house));
        return;
    default:
        if (!(waited & 127)) hold(rec, first_item(i));      /* (a menu may have been over it) */
        if (!game_call(c, WALKS, rec, 600)) return;
        MEM_W16(rec + 182, (uint16_t)first_item(i));
        for (int k = 1; k < MEM_R16(MANY(i)); k++) game_call(c, SHIP, MEM_R16(THING(i, k)), 0);
        game_call(c, 0x80110118u, rec, 0);      /* the one in its hands: the game's own, with its sound */
        LOGI("sprites: %d shipped %d of %d", i, MEM_R16(MANY(i)), first_item(i));
        for (uint32_t k = 0; k < 24; k += 2) MEM_W16(PHASE(i) + k, 0);
        MEM_W16(rec + 40, 0);
        return;
    }
}
/* entries of 8010FBC4 (the cows and sheep, one after the other) and 8010FEF8 (the eggs); a0 the sprite, v0 1 nothing more to
 * do. Each thing is put with the others instead of brought to the bin. 1: done here */
int sprite_gathers(CPU *c, uint32_t at) {
    static int inside;
    uint32_t rec = c->r[4], a1 = c->r[5], ra = c->r[31];
    int i = index_of(rec), eggs = at == EGGS;
    if (inside || !g_cfg.spritehire || g_view2_run || i < 0) return 0;
    loads_ready();
    if (MEM_R16(PHASE(i)) > TO_BIN || MEM_R16(MANY(i)) > LOAD_MOST) { for (uint32_t k = 0; k < 24; k += 2) MEM_W16(PHASE(i) + k, 0); }
    c->r[2] = 0;
    if (MEM_R16(PHASE(i))) { carrying(c, i); c->r[2] = 0; return 1; }
    int item = MEM_R16(rec + 182), state = MEM_R16(rec + 40);
    if (made_row((uint32_t)item) >= 0 && state == (eggs ? 4 : 5)) {
        int n = MEM_R16(MANY(i));
        if (n < LOAD_MOST) { MEM_W16(THING(i, n), (uint16_t)item); MEM_W16(MANY(i), (uint16_t)(n + 1)); }
        else game_call(c, SHIP, made_of((uint32_t)item), 0);
        game_call(c, EMPTY_HANDS, rec, 0);
        MEM_W16(rec + 186, 0xFFFF);
        MEM_W16(rec + 40, 0);
    }
    inside = 1;
    c->r[4] = rec;
    c->r[5] = a1;
    call_addr(c, at);
    inside = 0;
    if (c->r[2] == 1 && MEM_R16(MANY(i))) { carry(c, i); c->r[2] = 0; }
    c->r[31] = ra;
    return 1;
}
/* entry of 8010F8E4 (a0 the sprite, a1 1 the barn; v0 1 done): it feeds, a trip to the fodder for each box. Here it takes
 * enough for them all: a box filled (state 5 done), on to the next. 1: done here */
int sprite_feeds(CPU *c) {
    static int inside;
    uint32_t rec = c->r[4], barn = c->r[5], ra = c->r[31];
    if (inside || !g_cfg.spritehire || g_view2_run || index_of(rec) < 0) return 0;
    int was = MEM_R16(rec + 40);
    inside = 1;
    call_addr(c, 0x8010F8E4u);
    inside = 0;
    c->r[31] = ra;
    if (was != 5 || MEM_R16(rec + 40) || c->r[2] == 1) return 1;
    uint32_t done = c->r[2];
    picking = 1;
    int more = own_pick(c, barn ? ANIMALS_KIND : COOP_KIND, 1) >= 0;
    picking = 0;
    if (more && game_call(c, barn ? 0x800F3A18u : 0x800F3BA0u, 1, 0)) { MEM_W16(rec + 182, barn ? 104 : 107); MEM_W16(rec + 40, 3); }
    c->r[2] = done;
    return 1;
}
/* the farmer comes into the barn or the coop: the ones with something to do there are at it */
static void be_there(CPU *c, int kind) {
    int hour = MEM_R16(HOUR), n = 0;
    if (hour < 6 || hour >= 20) return;
    for (int i = 0; i < SPRITE_COUNT; i++) {
        uint32_t rec = sprite(i);
        int action = MEM_R16(rec + 38), mine = duties(i);
        if (!with_animals(rec) || action == 12 || MEM_R16(rec + 48) == kind || MEM_R16(rec + 48) == HOUSE_KIND || (action == 10 && MEM_R16(rec + 48) != FARM_KIND)) continue;
        if (kind == COOP_KIND ? !(mine & HENS) || !coop_work(c) : !(mine & (COWS | SHEEP)) || !barn_work(c, i)) continue;
        unload(c, rec);
        game_call(c, EMPTY_HANDS, rec, 0);
        MEM_W16(rec + 48, (uint16_t)kind);
        MEM_W32(rec + 56, (uint32_t)(kind == COOP_KIND ? -900 + n * 400 : -1300 + n * 500));
        MEM_W32(rec + 60, 0);
        MEM_W32(rec + 64, (uint32_t)(kind == COOP_KIND ? -1500 : 1850));
        MEM_W16(rec + 184, (uint16_t)((MEM_R16(rec + 184) & ~0x140u) | 0x200u));
        MEM_W16(rec + 186, 0xFFFF);
        MEM_W16(rec + 190, 0);
        MEM_W32(rec + 52, MEM_R32(rec + 52) & ~0x800u);
        game_call(c, START_ACTION, rec, 10);
        MEM_W16(rec + 40, 0);
        n++;
    }
}

/* a sprite's frame (entry of 8010CD80, a0 the sprite; its caller moves it next with 8010CAA8): one
 * at work (actions 8-11: harvest, water, animals, coming to the farm) runs more than one, by its skill */
int sprite_update(CPU *c) {
    static int busy;
    uint32_t rec = c->r[4];
    uint16_t action = MEM_R16(rec + 38);
    if (busy || !g_cfg.spritehire || g_view2_run || index_of(rec) < 0) return 0;
    if ((action == 8 || action == 9) && resting[index_of(rec)] > 0) { resting[index_of(rec)]--; c->r[2] = 0; return 1; }
    loads_ready();
    if (action != 10 && MEM_R16(MANY(index_of(rec)))) unload(c, rec);
    if (action < 8 || action > 11) return 0;
    if (action == 10 && MEM_R16(rec + 48) == FARM_KIND && (MEM_R16(rec + 184) & 0x100u) && !MEM_R16(rec + 40) && !MEM_R16(MANY(index_of(rec))) && (duties(index_of(rec)) & (COWS | SHEEP)) && barn_work(c, index_of(rec))) {
        MEM_W16(rec + 184, (uint16_t)((MEM_R16(rec + 184) & ~0x100u) | 0x200u));       /* (there is more to do in the barn) */
        MEM_W16(rec + 186, 0xFFFF);
    }
    busy = 1;
    /* each frame puts the sprite on the frame's list of things (count at 80128810, up to 50,
     * cleared each frame by 800BE2B8): the extra frames' entries are dropped, or the list is
     * full early and the cows and sheep out on the farm walk a few steps, stop and turn, again
     * and again. The real frame, run next, puts the sprite on it as the game does. */
    uint32_t listed = MEM_R32(FRAME_LIST_COUNT);
    static int due[SPRITE_COUNT];
    int i = index_of(rec), job = MEM_R16(rec + 184) & 7u;
    int good = skill(rec, job & 1 ? 0 : job & 2 ? 1 : 2);
    due[i] += (job & 4 ? herds(good) : pace(good)) * (tea() ? 115 : 100) / 100;      /* (after their tea with all of them: 15 of a hundred faster, all Spring) */
    int n = due[i] / 100;
    due[i] %= 100;
    for (int k = 1; k < n; k++) {
        game_call(c, SPRITE_UPDATE, rec, 0);
        game_call(c, SPRITE_MOVE, rec, 0);
    }
    MEM_W32(FRAME_LIST_COUNT, listed);
    busy = 0;
    return 0;
}

/* the bed a sprite at work goes to next: 801105C8 (a0 the sprite) picks it with 80110658 (a0/a1 ->
 * the bed's column/row, a2 1 the farm / 0 the greenhouse, a3 and the 5th argument which test:
 * 80110790 ready to harvest, 80110838 / 80110890 to water), which starts at a bed drawn by lot and
 * takes the first one that wants the job: the sprite crosses the whole farm to it, then draws
 * another far away, and walks about more than it works. With the option the nearest bed that
 * wants the job is taken (steps of the 4 ways: x + z), not one another sprite is going to or
 * working. Farm beds: x = 400 col - 4200, z = 1400 - 400 row (45 a row); the greenhouse's:
 * x = 400 col - 1420, z = 1020 - 400 row (7 a row; 800D812C). */
#define PICK_FROM 0x801105C8u
#define FARM_FIELD 0x80071DFCu
#define GH_FIELD (0x8006C838u + 30956u)
#define GH_FLAG (0x8006C838u + 17620u)  /* halfword: the greenhouse built */
uint32_t gh_addr(uint32_t a);
uint32_t gh_fields(uint32_t n);

static uint32_t pick_sprite;

void sprite_pick_from(CPU *c) {
    pick_sprite = g_cfg.spritehire && !g_view2_run ? c->r[4] : 0;
}

static int taken(uint32_t rec, int32_t x, int32_t z) {
    for (int i = 0; i < SPRITE_COUNT; i++) {
        uint32_t o = sprite(i);
        uint16_t a = MEM_R16(o + 38);
        int16_t st = (int16_t)MEM_R16(o + 40);
        if (o == rec || a < 8 || a > 10 || (st != 1 && st != 2) || MEM_R16(o + 48) != MEM_R16(rec + 48)) continue;
        if ((int32_t)MEM_R32(o + 88) == x && (int32_t)MEM_R32(o + 96) == z) return 1;
    }
    return 0;
}

int sprite_pick_bed(CPU *c) {
    uint32_t rec = pick_sprite;
    pick_sprite = 0;
    if (!rec) return 0;
    int farm = c->r[6] != 0, clears = clearing(rec);
    uint32_t test = c->r[7] ? 0x80110790u : MEM_R32(c->r[29] + 16) ? 0x80110838u : 0x80110890u;
    uint32_t base = farm ? FARM_FIELD : GH_FIELD;
    int cols = farm ? 45 : 7;
    int n = farm ? 1125 : (int)gh_fields(49);
    if (!farm && MEM_R16(GH_FLAG) == 0) { c->r[2] = 1; return 1; }
    int32_t sx = (int32_t)MEM_R32(rec + 56), sz = (int32_t)MEM_R32(rec + 64);
    int best = -1, best_free = -1;
    int64_t bd = 0, bfd = 0;
    for (int i = 0; i < n; i++) {
        if (clears ? !farm || !to_clear(base + (uint32_t)i * 8u) : !game_call(c, test, gh_addr(base + (uint32_t)i * 8u), 0)) continue;
        int col = i % cols, row = i / cols;
        int32_t x = 400 * col - 4200, z = 1400 - 400 * row;
        if (!farm) gh_bed_xz(i, &x, &z);
        int64_t d = (int64_t)(x > sx ? x - sx : sx - x) + (z > sz ? z - sz : sz - z);
        if (best < 0 || d < bd) { best = i; bd = d; }
        if (!taken(rec, x, z) && (best_free < 0 || d < bfd)) { best_free = i; bfd = d; }
    }
    if (best_free >= 0) best = best_free;
    if (best < 0) { c->r[2] = 1; return 1; }       /* none: as the game's (v0 1) */
    MEM_W16(c->r[4], (uint16_t)(best % cols));
    MEM_W16(c->r[5], (uint16_t)(best / cols));
    MEM_W16(rec + 46, 1000);        /* the walk picks its way at once (sprite_walk_way): past the
                                     * count (1080 / speed at most), not 7FFF, which the +1 turns
                                     * negative and the way is never picked again */
    c->r[2] = 0;
    return 1;
}

/* The walk of the characters (800D12B8, a1 the speed) picks a way every 720 / speed calls (1080 every
 * other frame; the toggle at 80128D58) and keeps it until then: it tests the way ahead, to the left
 * (way - 1) and to the right (way + 1), 400 on (bits 1, 4, 2 of s3 when free), and 800D196C draws
 * one of them by lot, the lot leaning to the target's side when the walker has one (+52 0x2000,
 * x / z at +88 / +96; 800D1CFC, which also ends the walk when both are within 230 and one within
 * 50). A sprite at work goes far past its bed and round about. With the option a sprite at work
 * with a target takes the way that brings it nearest instead (the one of the axis still farther
 * off first, then the other; one blocked: a free one across, else back), and walks it only as far
 * as the target is on that axis (the count at +46 set so the next pick comes then). Ways: 0 z down,
 * 1 x down, 2 z up, 3 x up. The hook comes after the sll by 16 at 800D1744: the way is in the
 * upper half. */
#define WALK_TOGGLE 0x80128D58u

static int way_free(int way, int now, uint32_t free_bits) {
    if (way == now) return (free_bits & 1u) != 0;
    if (way == ((now + 3) & 3)) return (free_bits & 4u) != 0;
    if (way == ((now + 1) & 3)) return (free_bits & 2u) != 0;
    return 1;                       /* back: where it came from (tested as "ahead" next time) */
}

/* the cows and sheep the bell leads to the barn's door (bellherd, bell.c) walk the same way */
#define WALKERS (SPRITE_COUNT + BELL_WALKERS)

/* The bigger coop (80070D0A != 0; walk rectangles 80122C74) has the old half (z < -500) and the new
 * one (z > 300) with the first row of feed boxes (80127EC0: x -760 + 400 col, z -410; the second
 * row z 1990) and a wall between them for x -1200 to 1200: the only way across is the strip at
 * x 1200 to 1700 on the right. A sprite feeding the first row from the new half walked straight at
 * the box, was stopped 700 short of it and went round about for good. With the wall between, its
 * way goes by that strip: first across to x 1450, then along it to the target's half. */
#define COOP_BIG 0x80070D0Au
#define COOP_PASS_X 1450
static void coop_way(uint32_t rec, int32_t *tx, int32_t *tz) {
    if (MEM_R16(AREA_KIND) != COOP_KIND || MEM_R16(rec + 48) != COOP_KIND || !MEM_R16(COOP_BIG)) return;
    int32_t sx = (int32_t)MEM_R32(rec + 56), sz = (int32_t)MEM_R32(rec + 64);
    int target_old = *tz < 0, sprite_old = sz < -100;
    if (target_old == sprite_old) return;
    if (sx < COOP_PASS_X - 150) { *tx = COOP_PASS_X; *tz = sz; }
    else { *tx = COOP_PASS_X; *tz = target_old ? -600 : 500; }
}

/* an animal the bell calls takes the shortest way round (animalcare, path.c); one held up at the same place takes the
 * game's own picks for a while; the way is not known yet, or none: straight for the goal, as below */
static int shortest_way(CPU *c, uint32_t rec, uint32_t way, int n, uint32_t *to) {
    static int32_t at_x[BELL_WALKERS], at_z[BELL_WALKERS];
    static uint8_t held[BELL_WALKERS], game[BELL_WALKERS];
    int32_t speed = (int32_t)c->r[21], calls = 0, x = (int32_t)MEM_R32(rec + 56), z = (int32_t)MEM_R32(rec + 64);
    if (!g_cfg.animalcare || speed <= 0) return 0;
    int32_t every = (MEM_R32(WALK_TOGGLE) == 1 ? 1080 : 720) / speed;
    int pick = path_way(rec, speed, every, &calls);
    if (pick < 0) return 0;
    held[n] = x == at_x[n] && z == at_z[n] ? held[n] + 1 : 0;
    at_x[n] = x;
    at_z[n] = z;
    if (held[n] >= 3) { held[n] = 0; game[n] = 3; }
    if (game[n]) { game[n]--; *to = way; return 1; }
    MEM_W16(rec + 46, (uint16_t)(every - calls));
    *to = (uint32_t)pick << 16;
    return 1;
}

/* the way to the target for walker i (0.. the sprites, then the bell's animals) */
static uint32_t walk_toward(CPU *c, uint32_t rec, uint32_t way, int i) {
    int32_t speed = (int32_t)c->r[21];
    if (speed <= 0) return way;
    int now = MEM_R16(rec + 34) & 3;
    uint32_t free_bits = c->r[19];
    int32_t gx = (int32_t)MEM_R32(rec + 88), gz = (int32_t)MEM_R32(rec + 96);
    if (i < SPRITE_COUNT) coop_way(rec, &gx, &gz);
    int32_t dx = gx - (int32_t)MEM_R32(rec + 56);
    int32_t dz = gz - (int32_t)MEM_R32(rec + 64);
    int32_t ax = dx < 0 ? -dx : dx, az = dz < 0 ? -dz : dz;
    /* no nearer after a few picks (an animal or a wall across the way, gone round to and fro):
     * the game's own picks for a while, which go round it, then ours again */
    {
        static int32_t tx[WALKERS], tz[WALKERS], best[WALKERS];
        static uint8_t stall[WALKERS], game[WALKERS];
        int32_t x = gx, z = gz;
        if (x != tx[i] || z != tz[i]) { tx[i] = x; tz[i] = z; best[i] = ax + az; stall[i] = game[i] = 0; }
        if (game[i]) { game[i]--; best[i] = ax + az; return way; }
        if (ax + az < best[i] - 100) { best[i] = ax + az; stall[i] = 0; }
        else if (++stall[i] >= 4) { stall[i] = 0; game[i] = 6; return way; }
    }
    int wx = dx < 0 ? 1 : 3, wz = dz < 0 ? 0 : 2;
    int want[4], n = 0;
    int x_first = ax >= az;
    if (ax >= 50 && az >= 50) { want[n++] = x_first ? wx : wz; want[n++] = x_first ? wz : wx; }
    else if (ax >= 50 || az < 50) want[n++] = wx;
    else want[n++] = wz;
    if (az < 50 && ax < 50) want[n++] = wz;
    /* then the ways across (to go round), then back */
    int across[2] = { (want[0] + 1) & 3, (want[0] + 3) & 3 };
    int pick = -1;
    for (int k = 0; k < n && pick < 0; k++) if (way_free(want[k], now, free_bits)) pick = want[k];
    for (int k = 0; k < 2 && pick < 0; k++)
        if (across[k] != ((now + 2) & 3) && way_free(across[k], now, free_bits)) pick = across[k];
    /* the way to the target blocked, the target near on that axis and the other lined up: the
     * test 400 on hits what the target is at (the trough in the barn, the greenhouse's wall by its
     * door), and the sprite went to and fro across it for good. It goes on that way: the move
     * itself is not stopped, and the walk ends 230 short of the target. */
    if (pick < 0 || (pick != want[0] && n == 1)) {
        int32_t on = want[0] == 1 || want[0] == 3 ? ax : az, other = want[0] == 1 || want[0] == 3 ? az : ax;
        if (on < 800 && other < 50) pick = want[0];
    }
    if (pick < 0) return way;       /* only back, or nothing: the game's own pick */
    int32_t left = pick == 1 || pick == 3 ? ax : az;
    if (pick == want[0] || (n > 1 && pick == want[1])) {
        int32_t every = (MEM_R32(WALK_TOGGLE) == 1 ? 1080 : 720) / speed;
        int32_t calls = left / speed;
        if (calls < 1) calls = 1;
        if (calls < every) MEM_W16(rec + 46, (uint16_t)(every - calls));
    }
    return (uint32_t)pick << 16;
}

uint32_t sprite_walk_way(CPU *c, uint32_t way) {
    uint32_t rec = c->r[18];
    /* not in the second view's extra run of the frame (p2view.c): it puts the RAM back, but not the
     * counters below, and the co-op player with that window would walk the sprites another way */
    if (g_view2_run || !(MEM_R32(rec + 52) & 0x2000u)) return way;
    int animal = bell_walker(rec);
    uint32_t round_about;
    if (animal >= 0 && shortest_way(c, rec, way, animal, &round_about)) return round_about;
    if (animal >= 0) return walk_toward(c, rec, way, SPRITE_COUNT + animal);
    if (!g_cfg.spritehire || rec < SPRITES || rec >= SPRITES + SPRITE_COUNT * SPRITE_SIZE
        || (rec - SPRITES) % SPRITE_SIZE) return way;
    uint16_t action = MEM_R16(rec + 38);
    if (action < 8 || action > 11) return way;
    return walk_toward(c, rec, way, (int)((rec - SPRITES) / SPRITE_SIZE));
}

/* a sprite at work waters (801103E8) or harvests (8011031C) the bed 100 ahead of it (a0 the
 * sprite): the walk ends within 230 of the bed, and come in from the side the sprite faced the
 * next bed, already done, and went back to the same one again and again. With the option it
 * faces its bed first, along the axis it is farther off on (then 100 on is inside the bed). */
void sprite_face_bed(CPU *c) {
    uint32_t rec = c->r[4];
    if (!g_cfg.spritehire || g_view2_run || rec < SPRITES || rec >= SPRITES + SPRITE_COUNT * SPRITE_SIZE
        || (rec - SPRITES) % SPRITE_SIZE) return;
    uint16_t action = MEM_R16(rec + 38);
    if (action != 8 && action != 9) return;
    int32_t dx = (int32_t)MEM_R32(rec + 88) - (int32_t)MEM_R32(rec + 56);
    int32_t dz = (int32_t)MEM_R32(rec + 96) - (int32_t)MEM_R32(rec + 64);
    int32_t ax = dx < 0 ? -dx : dx, az = dz < 0 ? -dz : dz;
    if (ax < 50 && az < 50) return;
    if (ax > 400 || az > 400) return;      /* not at its bed */
    int way = ax >= az ? (dx < 0 ? 1 : 3) : (dz < 0 ? 0 : 2);
    MEM_W16(rec + 34, (uint16_t)((MEM_R16(rec + 34) & ~3u) | (uint16_t)way));
}

/* the talk's checks, each hook after the instruction: v0 = +184 & 8 (talked to once), v0 =
 * friendship < 50, v0 = the spring talks < 6 */
uint32_t sprite_talked(CPU *c, uint32_t talked) {
    return is_chef(c->r[18]) ? 8u : talked;
}

uint32_t sprite_friendship(CPU *c, uint32_t too_low) {
    return is_chef(c->r[18]) ? 0u : too_low;
}

uint32_t sprite_spring(uint32_t too_few) {
    return g_cfg.spritehire ? 0u : too_few;
}

/* entry of the hire menu (a0 the sprite): the days question is about to be shown */
void sprite_menu(CPU *c) {
    uint32_t rec = c->r[4];
    int16_t state = (int16_t)MEM_R16(rec + 40);
    if (!g_view2_run && g_cfg.spritehire && !is_chef(rec) && state == 2) { how_many = 1; want_text = T_DAYS; }
    if (g_view2_run || !is_chef(rec)) return;
    if (state == 0) phase = NONE;
    if (state != 2) return;
    if (phase == NONE) {
        int order[SPRITE_COUNT];
        most = free_sprites(order);
        if (most < 1) return;
        how_many = most;
        phase = COUNT;
        want_text = T_COUNT;
    } else if (phase == DAYS) {
        want_text = T_DAYS;
    }
}

/* the days question's answer (v1, copied from v0 by the hook's instruction: 0 none yet, 1.. the
 * line), s0 the sprite */
uint32_t sprite_days_answer(CPU *c, uint32_t answer) {
    uint32_t rec = c->r[16];
    if (g_view2_run || !g_cfg.spritehire || answer == 0) return answer;
    if (!is_chef(rec)) {                /* one by itself: the same price */
        if (answer > 3) return answer;
        how_many = 1;
        cost = DAY_PRICE * FOR_DAYS[answer - 1];
        if ((int32_t)MEM_R32(MONEY) < cost) { want_text = T_NO_MONEY; return 4; }
        MEM_W32(MONEY, MEM_R32(MONEY) - (uint32_t)cost);
        return answer;
    }
    if (phase == COUNT) {
        if (answer != 1) { phase = NONE; return 4; }
        phase = DAYS;
        MEM_W16(rec + 40, 2);       /* the days question next */
        return 0;
    }
    if (phase != DAYS) return answer;
    if (answer < 1 || answer > 3) { phase = NONE; return 4; }
    hire_days = FOR_DAYS[answer - 1] + 1;
    cost = how_many * DAY_PRICE * FOR_DAYS[answer - 1];
    if ((int32_t)MEM_R32(MONEY) < cost) {
        phase = NO_MONEY;
        want_text = T_NO_MONEY;     /* in place of the "never mind" one */
        return 4;
    }
    MEM_W32(MONEY, MEM_R32(MONEY) - (uint32_t)cost);
    phase = HIRE;
    want_text = T_DONE;
    return 1;                       /* the game's own "OK" (it stores 2 days, put right below) */
}

/* after the game stored the Chef's days (8010E98C): the hire */
void sprite_hired(CPU *c) {
    if (g_view2_run || !is_chef(c->r[16]) || phase != HIRE) return;
    int order[SPRITE_COUNT], n = free_sprites(order);
    uint32_t job = MEM_R16(sprite(CHEF) + 184) & 7u;
    int chef_goes = 0;
    if (how_many > n) how_many = n;
    for (int k = 0; k < how_many; k++) {
        uint32_t rec = sprite(order[k]);
        MEM_W16(rec + 180, (uint16_t)hire_days);
        MEM_W16(rec + 184, (uint16_t)((MEM_R16(rec + 184) & ~0x47u) | 0x40u | job));
        if (order[k] == CHEF) chef_goes = 1;
    }
    if (!chef_goes) {
        uint32_t rec = sprite(CHEF);
        MEM_W16(rec + 180, 0);
        MEM_W16(rec + 184, (uint16_t)(MEM_R16(rec + 184) & ~0x47u));
    }
    LOGI("sprites: %d hired for %d days (%dG)", how_many, hire_days - 1, cost);
    phase = NONE;
}

/* the words: A-Z 0.., a-z 0x20.., 0-9 0x40..; '\n' a new line, '|' the start of the answers,
 * '#' the number of sprites (its place kept in count_at) */
static uint32_t put(uint32_t at, uint16_t h) {
    if (at < TEXT_MAX) MEM_W16(TEXT_BUF + at * 2, h);
    return at + 1;
}

static uint32_t put_number(uint32_t at, int v) {
    char d[12];
    int n = 0;
    do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) at = put(at, game_digit(d[--n] - '0'));
    return at;
}

static uint32_t put_words(uint32_t at, const char *s) {
    for (; *s; s++) {
        char ch = *s;
        int g = pt_glyph(&s);
        if (g >= 0) at = put(at, (uint16_t)g);
        else if (ch >= 'A' && ch <= 'Z') at = put(at, (uint16_t)(ch - 'A'));
        else if (ch >= 'a' && ch <= 'z') at = put(at, (uint16_t)(0x20 + ch - 'a'));
        else if (ch >= '0' && ch <= '9') at = put(at, (uint16_t)(0x40 + ch - '0'));
        else if (ch == ' ') at = put(at, 0x0FFD);
        else if (ch == ',') at = put(at, 0x8C);
        else if (ch == '.') at = put(at, 0x6C);
        else if (ch == '?') at = put(at, 0x62);
        else if (ch == '!') at = put(at, 0x63);
        else if (ch == ':') at = put(at, 0x66);
        else if (ch == '<') at = put(at, ARROW_LEFT);
        else if (ch == '>') at = put(at, ARROW_RIGHT);
        else if (ch == '\'' && (s[1] == 'm' || s[1] == 'l' || s[1] == 's')) {
            /* 'm 'l 's are glyphs of their own (the game writes I'll as I, 'l, l) */
            s++;
            at = put(at, *s == 'm' ? 0x54 : *s == 'l' ? 0x52 : 0x51);
        } else if (ch == '\'') at = put(at, 0x8D);
        else if (ch == '\n') at = put(at, 0xFFFE);
        else if (ch == '|') {
            at = put(at, 0x0FFC);
            at = put(at, 0x0FF8);
            at = put(at, 0xFFFE);
            at = put(at, 0x0FF6);
        } else if (ch == '#') {
            count_at = (int)at;
            at = put(at, game_digit(how_many));
        }
    }
    return at;
}

/* for the other talks that write a text of ours (outfit.c) */
uint32_t talk_put_words(uint32_t at, const char *s) { return put_words(at, s); }
uint32_t talk_put_number(uint32_t at, int v) { return put_number(at, v); }
uint32_t talk_put(uint32_t at, uint16_t h) { return put(at, h); }
void talk_load_arrows(void) { load_arrows(); }
uint32_t talk_game_call(CPU *c, uint32_t at, uint32_t a0, uint32_t a1) { return game_call(c, at, a0, a1); }

/* a sprite under contract (a day or more left and a job) */
static int under_contract(uint32_t rec) {
    return MEM_R16(rec + 180) >= 1 && (MEM_R16(rec + 184) & 7u);
}

/* the sprites under contract: the most the menu's "how many" goes up to */
static int contracted(void) {
    int n = 0;
    for (int i = 0; i < SPRITE_COUNT; i++)
        if (under_contract(sprite(i))) n++;
    return n;
}

/* the others in the order a job, a renewal or a dismissal takes them after the one talked to:
 * the other way round from the hire's (the Chef, hired last, first) */
static uint32_t in_order(int k) { return sprite(k == 0 ? CHEF : SPRITE_COUNT - k); }

/* the job index (0 harvest, 1 water, 2 animals) of a sprite's bits */
static int job_of(uint32_t rec) {
    uint32_t job = MEM_R16(rec + 184);
    return job & 1u ? 0 : job & 2u ? 1 : 2;
}

/* the job menu: the first line says how many are at each job; the first answer picks what to do
 * (left / right: the three jobs, renew 1, 3 or 7 days, dismiss), the second how many of
 * them (left / right: 1 .. all under contract, the one talked to first), the third leaves (with
 * the days left) */
#define PICK_RENEW 4               /* 4 renew 1 day, 5 3 days, 6 7 */
#define PICK_DISMISS 7
#define PICKS 7
#define PICK_FIELD 26              /* the answers' glyphs (padded): rewritten in place by left / right */
#define MANY_FIELD 22

static int is_renewal(int pick) { return pick >= PICK_RENEW && pick < PICK_DISMISS; }
static int pick_price(void) { return many * DAY_PRICE * FOR_DAYS[job_pick - PICK_RENEW]; }

static uint32_t put_job_pick(uint32_t at) {
    uint32_t start = at;
    static const char *const pt[3] = { "Colher", "Regar", "Animais" };
    static const char *const en[3] = { "Harvest", "Water", "Animals" };
    if (job_pick == PICK_DISMISS) {
        at = put_words(at, GAME_PT ? "< Dispensar >" : "< Dismiss >");
    } else if (job_pick >= PICK_RENEW) {
        if (GAME_PT) at = put_words(at, job_pick == 6 ? "Renovar < 7 dias > " : job_pick == 5 ? "Renovar < 3 dias > " : "Renovar < 1 dia > ");
        else at = put_words(at, job_pick == 6 ? "Renew < 7 days > " : job_pick == 5 ? "Renew < 3 days > " : "Renew < 1 day > ");
        at = put_number(at, pick_price());
        at = put_words(at, "G");
    } else {
        at = put_words(at, GAME_PT ? "Trocar para < " : "Switch to < ");
        at = put_words(at, (GAME_PT ? pt : en)[job_pick - 1]);
        at = put_words(at, " >");
    }
    while (at - start < PICK_FIELD) at = put(at, 0x0FFD);
    return at;
}

static uint32_t put_many(uint32_t at) {
    uint32_t start = at;
    at = put_words(at, GAME_PT ? "Quantos: < " : "How many: < ");
    at = put_number(at, many);
    at = put_words(at, GAME_PT ? " > de nós" : " > of us");
    while (at - start < MANY_FIELD) at = put(at, 0x0FFD);
    return at;
}

/* the job menu's first line: how many under contract are at each job */
static uint32_t put_job_line(uint32_t at) {
    int n[3] = { 0, 0, 0 };
    for (int i = 0; i < SPRITE_COUNT; i++)
        if (under_contract(sprite(i))) n[job_of(sprite(i))]++;
    static const char *const pt[3] = { "Colher ", " Regar ", " Animais " };
    static const char *const en[3] = { "Harvest ", " Water ", " Animals " };
    for (int j = 0; j < 3; j++) {
        at = put_words(at, (GAME_PT ? pt : en)[j]);
        at = put_number(at, n[j]);
    }
    return at;
}

/* the last answer: leave, with the days left (today too: the last day it works) */
static uint32_t put_leave(uint32_t at, uint32_t rec) {
    int days = MEM_R16(rec + 180);
    if (GAME_PT) {
        at = put_words(at, days == 1 ? " Sair. Falta " : " Sair. Faltam ");
        at = put_number(at, days);
        at = put_words(at, days == 1 ? " dia." : " dias.");
    } else {
        at = put_words(at, " Leave. ");
        at = put_number(at, days);
        at = put_words(at, days == 1 ? " day left." : " days left.");
    }
    return at;
}

/* a text was loaded (80022A94): written over when one of ours is wanted */
void sprite_text_loaded(void) {
    if (g_view2_run) return;
    if (want_text != T_JOBS) job_menu = many_at = job_at = 0;  /* another text: the job menu was left */
    if (!want_text) return;
    int which = want_text;
    want_text = T_NONE;
    uint32_t at = TEXT_HEAD;
    if (GAME_PT) switch (which) {   /* the Portuguese translation's game: the same texts in Portuguese */
    case T_COUNT:
        load_arrows();
        at = put_words(at, "Quantos de nós devem ir?\nUse esquerda e direita.| Mandar < # > de nós\n Ah, deixa para lá.");
        break;
    case T_DAYS:
        at = put_words(at, "Por quanto tempo vamos\ntrabalhar, budum?| 1 dia, ");
        at = put_number(at, how_many * DAY_PRICE);
        at = put_words(at, "G\n 3 dias, ");
        at = put_number(at, how_many * DAY_PRICE * 3);
        at = put_words(at, "G\n 1 semana, ");
        at = put_number(at, how_many * DAY_PRICE * 7);
        at = put_words(at, "G\n Ah, deixa para lá.");
        break;
    case T_DONE:
        at = put_words(at, "Certo. ");
        at = put_number(at, how_many);
        at = put_words(at, how_many == 1 ? " de nós vai ajudar a\npartir de amanhã às 6h, budum."
                                         : " de nós vão ajudar a\npartir de amanhã às 6h, budum.");
        break;
    case T_NO_MONEY:
        at = put_words(at, "Vai custar ");
        at = put_number(at, cost);
        at = put_words(at, "G, budum.\nVolte quando tiver o dinheiro.");
        phase = NONE;
        break;
    case T_JOBS:
        load_arrows();
        at = put_job_line(at);
        at = put_words(at, "| ");
        job_at = (int)at;
        at = put_job_pick(at);
        at = put_words(at, "\n ");
        many_at = (int)at;
        at = put_many(at);
        at = put_words(at, "\n");
        at = put_leave(at, job_sprite);
        job_menu = 2;
        break;
    } else switch (which) {
    case T_COUNT:
        load_arrows();
        at = put_words(at, "How many of us should go?\nPress left or right to pick.| Send < # > of us\n Oh, never mind.");
        break;
    case T_DAYS:
        at = put_words(at, "How long should we work,\nbudum?| 1 day, ");
        at = put_number(at, how_many * DAY_PRICE);
        at = put_words(at, "G\n 3 days, ");
        at = put_number(at, how_many * DAY_PRICE * 3);
        at = put_words(at, "G\n 1 week, ");
        at = put_number(at, how_many * DAY_PRICE * 7);
        at = put_words(at, "G\n Oh, never mind.");
        break;
    case T_DONE:
        at = put_words(at, "OK. ");
        at = put_number(at, how_many);
        at = put_words(at, " of us will help from\n6AM tomorrow, budum.");
        break;
    case T_NO_MONEY:
        at = put_words(at, "That would be ");
        at = put_number(at, cost);
        at = put_words(at, "G, budum.\nCome back when you have it.");
        phase = NONE;
        break;
    case T_JOBS:
        load_arrows();
        at = put_job_line(at);
        at = put_words(at, "| ");
        job_at = (int)at;
        at = put_job_pick(at);
        at = put_words(at, "\n ");
        many_at = (int)at;
        at = put_many(at);
        at = put_words(at, "\n");
        at = put_leave(at, job_sprite);
        job_menu = 2;
        break;
    }
    put(at, 0xFFFF);
}

/* the farm: the kind of area (the map's number is not always 20 + the season there: 19 and 0
 * were seen on the farm) */
static int on_farm(void) {
    return MEM_R16(AREA_KIND) == FARM_KIND || MEM_R32(MAP_NOW) - FARM_MAP <= 3u;
}

/* the barn or the coop (a sprite's +48 there is the same kind) */
static int animals_kind(uint32_t kind) {
    return kind == ANIMALS_KIND || kind == COOP_KIND;
}

static int in_greenhouse(void) {
    return MEM_R16(AREA_KIND) == GREENHOUSE_KIND;
}

/* the talk's text (after 8010DC98: a0 bank, a1 number; s2 the sprite): one under contract asks
 * whether to do another job */
void sprite_talk_text(CPU *c) {
    uint32_t rec = c->r[18];
    if (g_view2_run || !g_cfg.spritehire || (!on_farm() && !in_greenhouse() && !animals_kind(MEM_R16(AREA_KIND))) || MEM_R16(rec + 180) < 1
        || !(MEM_R16(rec + 184) & 7u)) return;
    job_sprite = rec;
    job_menu = 1;
    renew_count = contracted();
    many = 1;
    {   /* the job offered first: the next one after the sprite's */
        uint32_t job = MEM_R16(rec + 184);
        job_pick = job & 1u ? 2 : job & 2u ? 3 : 1;
    }
    c->r[4] = 2;
    c->r[5] = (uint32_t)(int32_t)(int16_t)MEM_R16(SPRITE_TEXTS + MEM_R16(rec + 172) * 2u);
    want_text = T_JOBS;
}

/* a sprite shown where the farmer is (moved and drawn by 8010C800: its +48 is the area's kind) */
static int in_view(uint32_t rec) {
    uint32_t kind = MEM_R16(rec + 48);
    return (kind == FARM_KIND && on_farm()) || (kind == GREENHOUSE_KIND && in_greenhouse())
        || (animals_kind(kind) && kind == MEM_R16(AREA_KIND));
}

/* off to the farm at once: it arrives (action 11) and starts its job; with 0x40 clear it works
 * meanwhile, as one out of sight (8010CAD4) */
static void go_to_farm(CPU *c, uint32_t rec) {
    MEM_W16(rec + 48, FARM_KIND);
    MEM_W16(rec + 184, (uint16_t)(MEM_R16(rec + 184) & ~0x40u));
    MEM_W16(rec + 190, 0);
    game_call(c, START_ACTION, rec, 11);
}

/* a sprite's new job (1 harvest, 2 water, 3 animals: the bits 1, 2, 4).
 * The job is chosen once, when the sprite reaches the farm: action 11 starts action 8, 9 or 10
 * (harvest, water, animals; 8010F324) with 8010CE80, and a talk on the farm doesn't stop it. A
 * sprite at work starts the new job's action the same way (the action it would go back to, +190,
 * too). In the barn or the coop (a job of the fields) the sprite leaves at once for the farm: a
 * sprite is where its +48 (the kind of area, as 800A0466) says, and is moved and drawn only there
 * (8010C800). One not shown (the others the menu sends) goes to the farm the same way in work
 * hours, to start the new job there; at home it starts it the next morning. */
static void set_job(CPU *c, uint32_t rec, uint32_t answer) {
    crew(rec, answer == 4);
    if (answer == 4) answer = 1;
    MEM_W16(rec + 184, (uint16_t)((MEM_R16(rec + 184) & ~7u) | (1u << (answer - 1))));
    uint16_t saved = MEM_R16(rec + 38);
    uint16_t kind = MEM_R16(rec + 48);
    int work_hours = saved != 12 && MEM_R16(HOUR) - 6u < 15u;
    if (!in_view(rec)) {
        if (work_hours && (kind == FARM_KIND || kind == GREENHOUSE_KIND || animals_kind(kind)))
            go_to_farm(c, rec);
    } else if (kind == GREENHOUSE_KIND) {
        /* in the greenhouse: watering goes on there (action 9 works the greenhouse's beds with +48
         * 6); another job sends the sprite to the farm at once, as from the barn (action 11) */
        if (answer == 2 && saved != 9 && work_hours) {
            MEM_W16(rec + 184, (uint16_t)(MEM_R16(rec + 184) & ~0x40u));
            MEM_W16(rec + 190, 0);
            game_call(c, START_ACTION, rec, 9);
        } else if (answer != 2 && work_hours) {
            go_to_farm(c, rec);
        }
    } else if (animals_kind(kind)) {
        if (answer != 3) go_to_farm(c, rec);
    } else if (saved >= 8 && saved <= 10) {
        if (answer == 3) MEM_W16(rec + 34, 3);
        game_call(c, START_ACTION, rec, 7 + answer);
        if (MEM_R16(rec + 190) >= 8 && MEM_R16(rec + 190) <= 10) MEM_W16(rec + 190, (uint16_t)(7 + answer));
    } else if (work_hours) {
        /* done for the day (0x40, walking about): back to work at the new job, in work hours
         * (from 21h the sprites go home: action 12, 8010CE00) */
        MEM_W16(rec + 184, (uint16_t)(MEM_R16(rec + 184) & ~0x40u));
        MEM_W16(rec + 190, 0);
        if (answer == 3) MEM_W16(rec + 34, 3);
        game_call(c, START_ACTION, rec, 7 + answer);
    }
    LOGI("sprites: sprite %u now on job %u (action %u -> %u)", MEM_R16(rec + 172), answer, saved,
         MEM_R16(rec + 38));
}

/* "how many" to a job: that many at it in all (ones already there count), the one talked to
 * first, then others from the job with the most (so the rest stay as spread as they were) */
static void send_to_job(CPU *c, uint32_t answer, int n) {
    int want = (int)answer - 1;
    if (job_of(job_sprite) != want) set_job(c, job_sprite, answer);
    int have = 0;
    for (int k = 0; k < SPRITE_COUNT; k++)
        if (under_contract(sprite(k)) && job_of(sprite(k)) == want) have++;
    for (; have < n; have++) {
        int count[3] = { 0, 0, 0 };
        for (int k = 0; k < SPRITE_COUNT; k++) {
            uint32_t rec = in_order(k);
            if (rec != job_sprite && under_contract(rec) && job_of(rec) != want) count[job_of(rec)]++;
        }
        int from = -1;
        for (int j = 0; j < 3; j++)
            if (count[j] && (from < 0 || count[j] > count[from])) from = j;
        if (from < 0) break;
        for (int k = 0; k < SPRITE_COUNT; k++) {
            uint32_t rec = in_order(k);
            if (rec != job_sprite && under_contract(rec) && job_of(rec) == from) {
                set_job(c, rec, answer);
                break;
            }
        }
    }
}

/* a menu answered (80022CDC, a0 = 1.. the line): the job menu's (1 or 2: do what the first line
 * picks to as many as the second says; 3 leave) */
void sprite_menu_answered(CPU *c, uint32_t answer) {
    if (g_view2_run || job_menu != 2) return;
    job_menu = 0;
    many_at = job_at = 0;
    if (answer != 1 && answer != 2) return;
    int n = many < 1 ? 1 : many;
    if (job_pick == PICK_DISMISS) {
        /* dismissed: no days left and no job (free for the Chef's hire); one at work goes home
         * as at 21h (action 12). The one talked to first, then the others in_order */
        int left = n;
        for (int k = -1; k < SPRITE_COUNT && left > 0; k++) {
            uint32_t rec = k < 0 ? job_sprite : in_order(k);
            if (k >= 0 && rec == job_sprite) continue;
            if (!under_contract(rec)) continue;
            uint16_t was = MEM_R16(rec + 38);
            MEM_W16(rec + 180, 0);
            MEM_W16(rec + 184, (uint16_t)((MEM_R16(rec + 184) & ~7u) | 0x40u));
            MEM_W16(rec + 190, 0);
            if (was >= 8 && was <= 11) game_call(c, START_ACTION, rec, 12);
            LOGI("sprites: sprite %u dismissed (action %u -> %u)", MEM_R16(rec + 172), was, MEM_R16(rec + 38));
            left--;
        }
        return;
    }
    if (job_pick >= PICK_RENEW) {
        /* renew: that many under contract (the one talked to first) get 1, 3 or 7 more days for
         * the price shown (talk again to see the days: no text can follow the answer) */
        int days = FOR_DAYS[job_pick - PICK_RENEW], price = pick_price();
        if ((int32_t)MEM_R32(MONEY) < price) {
            LOGI("sprites: renewing %d needs %dG", n, price);
            return;
        }
        MEM_W32(MONEY, MEM_R32(MONEY) - (uint32_t)price);
        int left = n;
        for (int k = -1; k < SPRITE_COUNT && left > 0; k++) {
            uint32_t rec = k < 0 ? job_sprite : in_order(k);
            if ((k >= 0 && rec == job_sprite) || !under_contract(rec)) continue;
            MEM_W16(rec + 180, (uint16_t)(MEM_R16(rec + 180) + days));
            left--;
        }
        LOGI("sprites: %d renewed for %d days (%dG)", n, days, price);
        return;
    }
    send_to_job(c, (uint32_t)job_pick, n);
}

/* each tick the text window is drawn (80022B98): left / right change how many, or in the job
 * menu what to do (first answer) and how many (second) */
void sprite_text_tick(CPU *c) {
    if (g_view2_run) return;
    if (job_menu == 2 && job_at && many_at) {
        uint32_t held = MEM_R32(MEM_R32(PAD_STATE));
        uint32_t pressed = held & ~pad_was;
        pad_was = held;
        if (!(pressed & (PAD_LEFT | PAD_RIGHT))) return;
        uint16_t line = MEM_R16(MENU_CURSOR);
        int most_many = renew_count > 0 ? renew_count : 1;
        if (line == 0) {
            int was_renew = is_renewal(job_pick);
            job_pick = pressed & PAD_RIGHT ? job_pick % PICKS + 1 : (job_pick + PICKS - 2) % PICKS + 1;
            int is_renew = is_renewal(job_pick);
            /* a renewal is for all of them unless fewer are picked; the rest start at 1 */
            if (is_renew && !was_renew) many = most_many;
            else if (!is_renew && was_renew) many = 1;
            put_job_pick((uint32_t)job_at);
            put_many((uint32_t)many_at);
        } else if (line == 1) {
            many = pressed & PAD_RIGHT ? (many >= most_many ? 1 : many + 1) : (many <= 1 ? most_many : many - 1);
            put_many((uint32_t)many_at);
            if (is_renewal(job_pick)) put_job_pick((uint32_t)job_at);
        } else return;
        game_call(c, SOUND, 5, 0);
        return;
    }
    if (phase != COUNT || !count_at) return;
    uint32_t held = MEM_R32(MEM_R32(PAD_STATE));
    uint32_t pressed = held & ~pad_was;
    pad_was = held;
    int was = how_many;
    if (pressed & PAD_RIGHT) how_many = how_many >= most ? 1 : how_many + 1;
    if (pressed & PAD_LEFT) how_many = how_many <= 1 ? most : how_many - 1;
    if (how_many == was) return;
    MEM_W16(TEXT_BUF + (uint32_t)count_at * 2, game_digit(how_many));
    game_call(c, SOUND, 5, 0);
}

/* ------------------------------------------------------------------ the notebook in their house: who does what (3ds/ui.c shows it) */
#define NOTEBOOK_X 180                   /* on the table, at its end by the door */
#define NOTEBOOK_Z (-700)
#define FRIEND 50
/* The book that lies on Chef's kitchen counter, once more: its polygons, found in the house's model by where they are, are copied to
 * the table, half as big again, with its yellow made the green of a bed there. Drawn by the game's own drawer of a part. */
#define BOOK_PART 0x8001CD00u            /* (the sprinklers' place: they are not here) as a part's record, 28 bytes */
#define BOOK_CORNERS 0x8001CD20u         /* 8 bytes each */
#define BOOK_POLYS 0x8001CDC0u           /* to 8001CFF0 */
#define BOOK_COVER 0x3AA4u               /* the colours of its cover */
#define GREEN_Y 32                       /* ours, at 960 of the VRAM */
#define GREEN ((uint32_t)GREEN_Y << 6 | 960u >> 4)
#define PAGES ((uint32_t)(GREEN_Y + 1) << 6 | 960u >> 4)
#define AREA_MODEL 0x80128818u
#define DRAW_PART 0x8001C37Cu
static int book_copied;
static int copy_book(uint32_t model) {
    static const int16_t LO[3] = { -1385, -145, -40 }, HI[3] = { -1255, -115, 110 }, MID[3] = { -1320, -120, 37 }, TO[3] = { NOTEBOOK_X, -162, NOTEBOOK_Z };
    uint32_t table = model + 12, to = BOOK_POLYS;
    int parts = (int)MEM_R32(model + 8), n = 0, corners = 0;
    for (int i = 0; i < parts && i < 200; i++) {
        uint32_t part = table + 28u * (uint32_t)i, from = table + MEM_R32(part), p = table + MEM_R32(part + 16);
        for (int k = (int)MEM_R32(part + 20); k > 0; k--) {
            uint32_t kind = MEM_R32(p) >> 16 & 0xFDFFu, size, at;
            if (kind == 0x2D01u) { size = 32; at = 24; } else if (kind == 0x3D01u) { size = 44; at = 36; }
            else { size = kind == 0x2101u || kind == 0x2901u ? 16 : kind == 0x3101u ? 24 : kind == 0x3501u ? 36 : kind == 0x2501u || kind == 0x3901u ? 28 : 0; at = 0; }
            if (!size) return 0;
            int in = at != 0;
            for (uint32_t j = 0; j < 4 && in; j++) for (uint32_t a = 0; a < 3; a++) {
                int v = (int16_t)MEM_R16(from + 8u * MEM_R16(p + at + j * 2) + a * 2);
                in &= v >= LO[a] && v <= HI[a];
            }
            /* (those of one colour first, as the drawer wants them: here they come so) */
            if (in && n < 8 && to + size <= 0x8001CFF0u) {
                for (uint32_t j = 0; j < size; j += 4) MEM_W32(to + j, MEM_R32(p + j));
                int flat = MEM_R16(from + 8u * MEM_R16(p + at) + 2) == MEM_R16(from + 8u * MEM_R16(p + at + 4) + 2) && MEM_R16(from + 8u * MEM_R16(p + at) + 2) == MEM_R16(from + 8u * MEM_R16(p + at + 2) + 2);
                if (MEM_R16(p + 6) == BOOK_COVER) MEM_W16(to + 6, (uint16_t)(flat ? GREEN : PAGES));       /* (its sides: the pages) */
                if (MEM_R16(p + 6) == BOOK_COVER && !flat) for (uint32_t j = 20; j < at; j += 4) MEM_W32(to + j, n & 1 ? 0x788A8Cu : 0x8EA0A4u);
                for (uint32_t j = 0; j < 4; j++) {
                    int16_t v[3];
                    for (uint32_t a = 0; a < 3; a++) v[a] = (int16_t)(TO[a] + ((int16_t)MEM_R16(from + 8u * MEM_R16(p + at + j * 2) + a * 2) - MID[a]) * 3 / 2);
                    int m = 0;
                    while (m < corners && ((int16_t)MEM_R16(BOOK_CORNERS + (uint32_t)m * 8) != v[0] || (int16_t)MEM_R16(BOOK_CORNERS + (uint32_t)m * 8 + 2) != v[1] || (int16_t)MEM_R16(BOOK_CORNERS + (uint32_t)m * 8 + 4) != v[2])) m++;
                    if (m == corners) {
                        if (corners == 20) return 0;
                        for (uint32_t a = 0; a < 3; a++) MEM_W16(BOOK_CORNERS + (uint32_t)m * 8 + a * 2, (uint16_t)v[a]);
                        MEM_W16(BOOK_CORNERS + (uint32_t)m * 8 + 6, 0);
                        corners++;
                    }
                    MEM_W16(to + at + j * 2, (uint16_t)m);
                }
                to += size;
                n++;
            }
            p += size;
        }
    }
    MEM_W32(BOOK_PART, BOOK_CORNERS - BOOK_PART); MEM_W32(BOOK_PART + 4, (uint32_t)corners);
    MEM_W32(BOOK_PART + 8, 0); MEM_W32(BOOK_PART + 12, 0);
    MEM_W32(BOOK_PART + 16, BOOK_POLYS - BOOK_PART); MEM_W32(BOOK_PART + 20, (uint32_t)n); MEM_W32(BOOK_PART + 24, 1);
    LOGI("sprites: the book, %d polygons, %d corners", n, corners);
    return n > 0;
}
static void green_cover(void) {          /* (the cover's sixteen go from dark to light too) */
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0((uint32_t)GREEN_Y << 16 | 960u);
    gpu_write_gp0(2u << 16 | 16u);
    uint32_t two = 0;
    for (int i = 0; i < 32; i++) {
        int v = 5 + (i & 15), c = i < 16 ? 0x8000 | (v * 3 / 10) << 10 | (v + v / 10) << 5 | v * 9 / 20 : 0x8000 | (17 + v / 2) << 10 | (19 + v / 2) << 5 | (20 + v / 2);
        two = i & 1 ? two | (uint32_t)c << 16 : (uint32_t)c;
        if (i & 1) gpu_write_gp0(two);
    }
}
/* in the drawing of a model (8001C194, its parts drawn; s3 the model): the house's */
void sprite_book_draw(CPU *c) {
    static unsigned frames;
    if (g_view2_run || !g_cfg.spritehire || MEM_R16(AREA_KIND) != HOUSE_KIND) { book_copied = 0; return; }
    uint32_t model = c->r[19];
    if (model != MEM_R32(AREA_MODEL) || MEM_R32(0x800A0490u)) return;
    if (!book_copied || MEM_R32(BOOK_PART + 16) != BOOK_POLYS - BOOK_PART) book_copied = copy_book(model) ? 1 : -1;
    if (book_copied < 0) return;
    if (!(frames++ & 63)) green_cover();
    uint32_t regs[32], hi = c->hi, lo = c->lo;
    memcpy(regs, c->r, sizeof regs);
    c->r[4] = BOOK_PART;
    c->r[5] = BOOK_PART;
    uint32_t set = MEM_R32(0x8005E3C0u), list = MEM_R32(set + 288);
    MEM_W32(set + 288, list - 32 * 4);               /* (before the table it lies on, in the drawing order) */
    call_addr(c, DRAW_PART);
    MEM_W32(set + 288, list);
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
}
/* entry of 800C907C, the button (a0 the player, a1 what is pressed), before anybody is spoken to: by the book and looking its way, and
 * nobody stands between. 1: opened */
int sprite_book_press(CPU *c) {
    uint32_t p = c->r[4];
    static const int8_t DX[4] = { 0, -1, 0, 1 }, DZ[4] = { -1, 0, 1, 0 };
    if (!(c->r[5] & 0x40u) || g_view2_run || !g_cfg.spritehire || MEM_R16(AREA_KIND) != HOUSE_KIND || p != 0x80071A00u || MEM_R16(p + 0x8A) || (MEM_R32(p + 0x6C) & (0x20801870u | 0x4000014Au))) return 0;
    int32_t px = (int32_t)MEM_R32(p + 256), pz = (int32_t)MEM_R32(p + 264), dx = NOTEBOOK_X - px, dz = NOTEBOOK_Z - pz;
    int d = MEM_R16(p + 56) & 3;
    int32_t ahead = dx * DX[d] + dz * DZ[d], aside = dx * DZ[d] - dz * DX[d];
    if (ahead <= 0 || ahead > 900 || aside > 420 || aside < -420) return 0;
    for (int i = 0; i < SPRITE_COUNT; i++) {
        uint32_t rec = sprite(i);
        if (MEM_R16(rec + 48) != HOUSE_KIND) continue;
        int32_t sx = (int32_t)MEM_R32(rec + 56) - px, sz = (int32_t)MEM_R32(rec + 64) - pz, on = sx * DX[d] + sz * DZ[d], off = sx * DZ[d] - sz * DX[d];
        if (off < 0) off = -off;
        if (on > 0 && on < 380 && off < 150 && (on < ahead || off < (aside < 0 ? -aside : aside))) return 0;       /* straight ahead: it is spoken to */
    }
    game_call(c, SOUND, 3, 0);
#ifdef __3DS__
    ui_sprites_open();
#endif
    mine_says("The sprites' notebook: see the screen below.");
    return 1;
}
static volatile int wanted;              /* 1 the jobs of BOARD, for so many days (0: only of who works already) */
static struct { uint8_t job[SPRITE_COUNT], mark[SPRITE_COUNT]; int days; } board;
static int hired;                        /* what was asked last was done */
int sprite_board_done(void) { int v = hired; hired = 0; return v; }
SpriteLine sprite_line(int i) {
    uint32_t rec = sprite(i);
    SpriteLine l = { 0 };
    l.which = MEM_R16(rec + 172);
    l.friendship = (int16_t)MEM_R16(rec + 22);
    l.ready = l.friendship >= FRIEND;
    for (int k = 0; k < 3; k++) l.skill[k] = skill(rec, k);
    l.days = MEM_R16(rec + 180);
    l.job = !under_contract(rec) ? 0 : clearing(rec) ? 4 : job_of(rec) + 1;
    return l;
}
int sprite_days_price(int days) { return days * DAY_PRICE; }
/* asked from the bottom screen: a job for one that works already, or the ones marked hired (or kept on) for so many days */
void sprite_board_job(int i, int job) { if (i >= 0 && i < SPRITE_COUNT && !wanted) { memset(&board, 0, sizeof board); board.job[i] = (uint8_t)job; board.mark[i] = 1; wanted = 1; } }
void sprite_board_hire(const uint8_t *job, int days) { if (wanted) return; for (int i = 0; i < SPRITE_COUNT; i++) { board.job[i] = job[i]; board.mark[i] = job[i] != 0; } board.days = days; wanted = 2; }
static void board_tick(CPU *c) {
    int what = wanted, n = 0;
    if (!what) return;
    if (what == 1) {
        for (int i = 0; i < SPRITE_COUNT; i++) if (board.mark[i] && under_contract(sprite(i)) && board.job[i]) set_job(c, sprite(i), board.job[i]);
        wanted = 0;
        return;
    }
    for (int i = 0; i < SPRITE_COUNT; i++) n += board.mark[i] && ((int16_t)MEM_R16(sprite(i) + 22) >= FRIEND || under_contract(sprite(i)));
    int price = n * sprite_days_price(board.days);
    hired = 0;
    if (!n) mine_says("Choose who works, and at what.");
    else if ((int32_t)MEM_R32(MONEY) < price) { char t[64]; snprintf(t, sizeof t, "That is %dG: you have %dG.", price, (int)MEM_R32(MONEY)); mine_says(t); }
    else {
        MEM_W32(MONEY, MEM_R32(MONEY) - (uint32_t)price);
        for (int i = 0; i < SPRITE_COUNT; i++) {
            uint32_t rec = sprite(i);
            if (!board.mark[i]) continue;
            if (under_contract(rec)) { MEM_W16(rec + 180, (uint16_t)(MEM_R16(rec + 180) + board.days)); continue; }
            if ((int16_t)MEM_R16(rec + 22) < FRIEND) continue;
            crew(rec, board.job[i] == 4);
            MEM_W16(rec + 180, (uint16_t)(board.days + 1));
            MEM_W16(rec + 184, (uint16_t)((MEM_R16(rec + 184) & ~0x47u) | 0x48u | 1u << ((board.job[i] == 4 ? 1 : board.job[i]) - 1)));
        }
        game_call(c, SOUND, 19, 0);
        hired = 1;
        mine_says("They help from 6AM tomorrow.");
    }
    wanted = 0;
}

/* each tick */
void sprite_tick(CPU *c) {
    static int seen_day = -1, in_by = -1;
    static unsigned ticks;
    if (g_view2_run || !g_cfg.spritehire) return;
    board_tick(c);
    {
        static int area_was = -1;
        int kind = MEM_R16(AREA_KIND);
        if (!MEM_R32(0x800A0490u) && kind != area_was) { area_was = kind; if (animals_kind((uint32_t)kind)) be_there(c, kind); }
    }
    int hour = MEM_R16(HOUR), day = MEM_R16(DATE) * 120 + MEM_R16(DATE + 2) * 30 + MEM_R16(DATE + 4);
    if (hour >= 7 && hour < 21) weather_today = MEM_R16(WEATHER);
    if (!MEM_R16(DATE + 2) && MEM_R16(0x80071A8Au) == 251 && !tea()) { MEM_W16(KEPT_TEA, (uint16_t)(MEM_R16(DATE) + 1)); mine_says("The sprites work faster all Spring!"); }       /* (the tea they give at the end of it) */
    if (++ticks & 31 || (MEM_R32(0x80071A6Cu) & 0x00800000u) || hour < 6) return;
    int hand = 0;
    for (int i = 0; i < SPRITE_COUNT; i++) hand |= under_contract(sprite(i)) && MEM_R16(sprite(i) + 184) & 4u && skill(sprite(i), 2) >= SKILLED;
    if (!hand) return;
    static int cared = -1;
    int farm = MEM_R16(AREA_KIND) == FARM_KIND && !MEM_R32(0x800A0490u);          /* (only there is it known where they can stand) */
    if (cared != day) {
        cared = day;
        for (uint32_t i = 0; i < 20; i++) { uint32_t a = 0x800749F4u + i * 184; if (MEM_R16(a)) MEM_W32(a + 52, MEM_R32(a + 52) | 6u); }     /* talked to, brushed */
    }
    if (seen_day != day && farm && hour < 18) {
        seen_day = day;
        int fine = !MEM_R16(WEATHER) && MEM_R16(DATE + 2) != 3;
        if (bell_send_all(fine)) mine_says(fine ? "The sprites let the animals out." : "The sprites keep the animals in.");
    }
    if (hour >= 18 && in_by != day && farm) { in_by = day; if (bell_send_all(0)) mine_says("The sprites brought the animals in."); }
}

void sprite_debug(int what) {
    static int step;
    if (what == DEBUG_SPRITES) { for (int i = 0; i < SPRITE_COUNT; i++) { MEM_W16(sprite(i) + 22, 200); MEM_W16(sprite(i) + 184, (uint16_t)(MEM_R16(sprite(i) + 184) | 8u)); } mine_says("Debug: the seven sprites like you enough to work."); }
    else if (what == DEBUG_SKILL) {
        static const uint8_t TO[4] = { 0, 104, 150, 255 };
        char t[48];
        for (int i = 0; i < SPRITE_COUNT; i++) for (uint32_t o = 174; o <= 178; o += 2) MEM_W16(sprite(i) + o, TO[step]);
        snprintf(t, sizeof t, "Debug: all their skills are %d.", TO[step]);
        mine_says(t);
        step = (step + 1) & 3;
    } else { MEM_W16(KEPT_TEA, tea() ? 0 : (uint16_t)(MEM_R16(DATE) + 1)); mine_says(tea() ? "Debug: they had their tea: faster, in Spring." : "Debug: no tea this Spring."); }
}
