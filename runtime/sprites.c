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
 * With the option, sprites work in spring too, their skills are kept at the highest (255), they
 * work spritespeed times as fast (1-6, 3 by default), and the Chef always asks: after the job he asks how
 * many of the sprites still free (left / right in his menu) and for how long, 1 week (200G a sprite)
 * or 30 days (450G a sprite), takes the money and sends that many to the same job (the others
 * first, the Chef himself last, so he stays home for the rest while any are left). The questions
 * are the game's own texts with new words: a text is written over where it is loaded (80022A94).
 * The rest of the hiring stays the game's own.
 *
 * Talking to a sprite under contract on the farm, in the greenhouse, or in the barn or the coop (a
 * day or more left: the last day it works too) shows how many are at each job and a menu: what to
 * do (a job, renew 1 week or 30 days, dismiss) and how many of them. A job sends that many to it
 * (the one talked to first; the days stay); a renewal gives that many 7 or 30 more days (the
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
/* frames a sprite at work runs in one: the spritespeed option (1 = the game's pace) */
static int in_view(uint32_t rec);
static int work_speed(void) { int v = g_cfg.spritespeed; return v < 1 ? 1 : v > 6 ? 6 : v; }
#define FRAME_LIST_COUNT 0x80128810u /* things put on the frame's list (800BE208, up to 50) */
#define SOUND 0x8001FABCu           /* a sound effect (5: the number window's) */
#define SPRITE_TEXTS 0x80127CF4u   /* each sprite's hire question (bank 2); +1 its "working" one */
#define FONT_X 896                  /* the font: 4-bit, 8x12 cells, 16 a row, at VRAM 896,0 */
#define ARROW_LEFT 0x9E             /* empty cells of the font: our arrows are drawn there */
#define ARROW_RIGHT 0x9F
#define WEEK_PRICE 200
#define MONTH_PRICE 450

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
 * (KEPT_CREW, a bit a sprite); skills that grow by the days worked, two a day; at 150 the harvest and the watering take the
 * eight squares around too, and one with the animals sees to all of them each morning (talked to, brushed) and sends them out or in
 * by the weather; at 255 they like working. */
#define SKILLED 150
#define MASTER 255
#define WEATHER 0x8007AD00u
#define RAIN 1
#define DATE 0x80070CF0u
#define SHIP 0x800F3BCCu
#define OWNED_BITS 0x80070D30u
static uint32_t weather_today;
static int index_of(uint32_t rec) { return rec >= SPRITES && rec < SPRITES + SPRITE_COUNT * SPRITE_SIZE && !((rec - SPRITES) % SPRITE_SIZE) ? (int)((rec - SPRITES) / SPRITE_SIZE) : -1; }
static int clearing(uint32_t rec) { int i = index_of(rec); return i >= 0 && g_cfg.spritehire && MEM_R16(rec + 184) & 1u && MEM_R16(KEPT_CREW) >> i & 1; }
static void crew(uint32_t rec, int on) { int i = index_of(rec); if (i >= 0) MEM_W16(KEPT_CREW, (uint16_t)(on ? MEM_R16(KEPT_CREW) | 1u << i : MEM_R16(KEPT_CREW) & ~(1u << i))); }
static int skill(uint32_t rec, int job) { return MEM_R16(rec + 174 + (uint32_t)job * 2); }
static int tea(void) { return !MEM_R16(DATE + 2) && MEM_R16(KEPT_TEA) == MEM_R16(DATE) + 1; }

/* the night (8010CB6C, a0 the sprite; the game's own adds 1 to the skill of its job, takes 2 of its friendship and a day) */
void sprite_night(CPU *c) {
    uint32_t rec = c->r[4], job = MEM_R16(rec + 184) & 7u;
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
        if (in_view(rec)) game_call(c, SOUND, 7, 0);
        return 1;
    }
    if (skill(rec, 0) < SKILLED || !target(rec, &gh, &col, &row)) return 0;
    inside = 1;
    c->r[4] = rec;
    call_addr(c, 0x8011031Cu);
    inside = 0;
    uint32_t got = c->r[2];
    for (int k = 0; k < 9; k++) {
        uint32_t at = field_at(gh, col + k % 3 - 1, row + k / 3 - 1);
        if (k == 4 || !at || !game_call(c, 0x80110790u, at, 0)) continue;
        uint32_t item = game_call(c, 0x800D85F8u, at, 0) & 0xFFFFu;
        if (item) game_call(c, SHIP, item, 0);
    }
    c->r[2] = got;
    c->r[31] = ra;
    return 1;
}
/* entry of 801103E8 (a0 the sprite: it waters the bed ahead) */
void sprite_waters(CPU *c) {
    uint32_t rec = c->r[4];
    int gh, col, row;
    sprite_face_bed(c);
    if (!g_cfg.spritehire || g_view2_run || index_of(rec) < 0 || skill(rec, 1) < SKILLED || !target(rec, &gh, &col, &row)) return;
    for (int k = 0; k < 9; k++) {
        uint32_t at = field_at(gh, col + k % 3 - 1, row + k / 3 - 1);
        if (k == 4 || !at || !(game_call(c, 0x80110838u, at, 0) || game_call(c, 0x80110890u, at, 0))) continue;
        water_square(c, gh, col + k % 3 - 1, row + k / 3 - 1);
    }
}
/* entry of 80110944 (a0 the area, a1 what is to do): which animal, which egg, drawn by lot. Not one another sprite is at. 1: done here */
int sprite_picks(CPU *c) {
    static int inside;
    uint32_t ra = c->r[31], a0 = c->r[4], a1 = c->r[5], me = ra == 0x8010FC54u ? c->r[17] : ra == 0x8010FF48u ? c->r[16] : 0;
    if (inside || !g_cfg.spritehire || g_view2_run || index_of(me) < 0) return 0;
    inside = 1;
    for (int k = 0; k < 12; k++) {
        c->r[4] = a0;
        c->r[5] = a1;
        call_addr(c, 0x80110944u);
        int got = (int16_t)c->r[2], busy = 0;
        if (got < 0) break;
        for (int i = 0; i < SPRITE_COUNT; i++) {
            uint32_t o = sprite(i);
            busy |= o != me && MEM_R16(o + 38) == 10 && MEM_R16(o + 40) && MEM_R16(o + 48) == MEM_R16(me + 48) && (int16_t)MEM_R16(o + 186) == got && (MEM_R16(o + 184) & 0x300u) == (MEM_R16(me + 184) & 0x300u);
        }
        if (!busy) break;
    }
    inside = 0;
    c->r[31] = ra;
    return 1;
}
/* entry of 800F3BCC (a0 a thing for the bin) from a sprite's shipping (back at 80110134, 8010D9D4): what comes of the animals has been through
 * the maker, if there is one */
void sprite_ships(CPU *c) {
    static const uint16_t MADE[][3] = { { 290, 136, 0 }, { 291, 137, 0 }, { 292, 138, 0 }, { 232, 229, 0 }, { NEW_ITEM + ITEM_EGG_P, NEW_ITEM + ITEM_MAYO_P, 0 }, { NEW_ITEM + ITEM_EGG_X, NEW_ITEM + ITEM_MAYO_X, 0 },
        { 139, 142, 1 }, { 140, 143, 1 }, { 141, 144, 1 }, { 227, 228, 1 }, { NEW_ITEM + ITEM_MILK_P, NEW_ITEM + ITEM_CHEESE_P, 1 }, { NEW_ITEM + ITEM_MILK_X, NEW_ITEM + ITEM_CHEESE_X, 1 },
        { 145, 148, 2 }, { 146, 149, 2 }, { 147, 150, 2 }, { 231, 230, 2 }, { NEW_ITEM + ITEM_WOOL_P, NEW_ITEM + ITEM_YARN_P, 2 }, { NEW_ITEM + ITEM_WOOL_X, NEW_ITEM + ITEM_YARN_X, 2 } };
    static const uint32_t MAKER[3] = { 0x100000u, 0x100u, 0x200u };
    if (!g_cfg.spritehire || g_view2_run || (c->r[31] != 0x80110134u && c->r[31] != 0x8010D9D4u)) return;
    for (unsigned i = 0; i < sizeof MADE / sizeof *MADE; i++)
        if ((c->r[4] & 0xFFFFu) == MADE[i][0] && MEM_R32(OWNED_BITS) & MAKER[MADE[i][2]]) { c->r[4] = MADE[i][1]; return; }
}

/* a sprite's frame (entry of 8010CD80, a0 the sprite; its caller moves it next with 8010CAA8): one
 * at work (actions 8-11: harvest, water, animals, coming to the farm) runs work_speed() frames */
void sprite_update(CPU *c) {
    static int busy;
    uint32_t rec = c->r[4];
    uint16_t action = MEM_R16(rec + 38);
    if (busy || !g_cfg.spritehire || g_view2_run || action < 8 || action > 11) return;
    busy = 1;
    /* each frame puts the sprite on the frame's list of things (count at 80128810, up to 50,
     * cleared each frame by 800BE2B8): the extra frames' entries are dropped, or the list is
     * full early and the cows and sheep out on the farm walk a few steps, stop and turn, again
     * and again. The real frame, run next, puts the sprite on it as the game does. */
    uint32_t listed = MEM_R32(FRAME_LIST_COUNT);
    static int more;                                /* (after their tea with all of them: 15 of a hundred faster, all Spring) */
    int n = work_speed();
    if (tea() && (more += 15 * n) >= 100) { more -= 100; n++; }
    for (int k = 1; k < n; k++) {
        game_call(c, SPRITE_UPDATE, rec, 0);
        game_call(c, SPRITE_MOVE, rec, 0);
    }
    MEM_W32(FRAME_LIST_COUNT, listed);
    busy = 0;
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
    if (g_view2_run || !is_chef(c->r[16]) || answer == 0) return answer;
    uint32_t rec = c->r[16];
    if (phase == COUNT) {
        if (answer != 1) { phase = NONE; return 4; }
        phase = DAYS;
        MEM_W16(rec + 40, 2);       /* the days question next */
        return 0;
    }
    if (phase != DAYS) return answer;
    if (answer != 1 && answer != 2) { phase = NONE; return 4; }
    hire_days = answer == 1 ? 8 : 31;
    cost = how_many * (answer == 1 ? WEEK_PRICE : MONTH_PRICE);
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
 * (left / right: the three jobs, renew 1 week, renew 30 days, dismiss), the second how many of
 * them (left / right: 1 .. all under contract, the one talked to first), the third leaves (with
 * the days left) */
#define PICK_RENEW 4               /* 4 renew 1 week, 5 renew 30 days */
#define PICK_DISMISS 6
#define PICKS 6
#define PICK_FIELD 26              /* the answers' glyphs (padded): rewritten in place by left / right */
#define MANY_FIELD 22

static int pick_price(void) { return many * (job_pick == 5 ? MONTH_PRICE : WEEK_PRICE); }

static uint32_t put_job_pick(uint32_t at) {
    uint32_t start = at;
    static const char *const pt[3] = { "Colher", "Regar", "Animais" };
    static const char *const en[3] = { "Harvest", "Water", "Animals" };
    if (job_pick == PICK_DISMISS) {
        at = put_words(at, GAME_PT ? "< Dispensar >" : "< Dismiss >");
    } else if (job_pick >= PICK_RENEW) {
        if (GAME_PT) at = put_words(at, job_pick == 5 ? "Renovar < 30 dias > " : "Renovar < 1 semana > ");
        else at = put_words(at, job_pick == 5 ? "Renew < 30 days > " : "Renew < 1 week > ");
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
        at = put_words(at, "Por quanto tempo vamos\ntrabalhar, budum?| 1 semana, ");
        at = put_number(at, how_many * WEEK_PRICE);
        at = put_words(at, "G\n 30 dias, ");
        at = put_number(at, how_many * MONTH_PRICE);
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
        at = put_words(at, "How long should we work,\nbudum?| 1 week, ");
        at = put_number(at, how_many * WEEK_PRICE);
        at = put_words(at, "G\n 30 days, ");
        at = put_number(at, how_many * MONTH_PRICE);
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
        /* renew: that many under contract (the one talked to first) get 7 or 30 more days for
         * the price shown (talk again to see the days: no text can follow the answer) */
        int month = job_pick == 5, price = pick_price();
        if ((int32_t)MEM_R32(MONEY) < price) {
            LOGI("sprites: renewing %d needs %dG", n, price);
            return;
        }
        MEM_W32(MONEY, MEM_R32(MONEY) - (uint32_t)price);
        int left = n;
        for (int k = -1; k < SPRITE_COUNT && left > 0; k++) {
            uint32_t rec = k < 0 ? job_sprite : in_order(k);
            if ((k >= 0 && rec == job_sprite) || !under_contract(rec)) continue;
            MEM_W16(rec + 180, (uint16_t)(MEM_R16(rec + 180) + (month ? 30 : 7)));
            left--;
        }
        LOGI("sprites: %d renewed for %d days (%dG)", n, month ? 30 : 7, price);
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
            int was_renew = job_pick == PICK_RENEW || job_pick == 5;
            job_pick = pressed & PAD_RIGHT ? job_pick % PICKS + 1 : (job_pick + PICKS - 2) % PICKS + 1;
            int is_renew = job_pick == PICK_RENEW || job_pick == 5;
            /* a renewal is for all of them unless fewer are picked; the rest start at 1 */
            if (is_renew && !was_renew) many = most_many;
            else if (!is_renew && was_renew) many = 1;
            put_job_pick((uint32_t)job_at);
            put_many((uint32_t)many_at);
        } else if (line == 1) {
            many = pressed & PAD_RIGHT ? (many >= most_many ? 1 : many + 1) : (many <= 1 ? most_many : many - 1);
            put_many((uint32_t)many_at);
            if (job_pick == PICK_RENEW || job_pick == 5) put_job_pick((uint32_t)job_at);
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
#define NOTEBOOK_X 400
#define NOTEBOOK_Y (-330)
#define NOTEBOOK_Z (-780)
#define HOUSE_KIND 40
#define FRIEND 50
/* a book with a green cover, on their table */
static const char *const BOOK[14] = {
    "........11111...",
    "......112222211.",
    "....1122333332221",
    "..1122333343332211",
    "11223344333322211",
    "1223333332221551.",
    "1122332221155651.",
    ".151122115566551.",
    ".1551115566551...",
    "..15555665511....",
    "...1555511.......",
    "....1111.........",
};
static const uint16_t BOOK_PAL[16] = { 0, 0x8000 | 3 << 10 | 6 << 5 | 3, 0x8000 | 6 << 10 | 13 << 5 | 6, 0x8000 | 9 << 10 | 19 << 5 | 9, 0x8000 | 13 << 10 | 28 << 5 | 27, 0x8000 | 18 << 10 | 25 << 5 | 27, 0x8000 | 24 << 10 | 30 << 5 | 31 };
#define BOOK_REC 0x8001CD00u             /* (the sprinklers' place: they are not here) */
#define BOOK_DATA 0x8001CD90u
#define BOOK_WORK 0x8001CFF0u
void sprite_book_draw(CPU *c) {
    static int there;
    static unsigned frames;
    if (g_view2_run || !g_cfg.spritehire || MEM_R16(AREA_KIND) != HOUSE_KIND) { there = 0; return; }
    if (!there || !(++frames & 127)) {
        uint8_t dots[512] = { 0 };
        for (int y = 0; y < 12; y++) for (int x = 0; x < 17 && BOOK[y][x]; x++) if (BOOK[y][x] >= '1') dots[(20 + y - 2) * 16 + (x + 7) / 2] |= (uint8_t)((BOOK[y][x] - '0') << ((x + 7) & 1) * 4);
        there = own_picture(BOOK_REC, BOOK_DATA, dots, 29, BOOK_PAL, 960, 0, 32);
        if (!there) return;
    }
    uint32_t regs[32], hi = c->hi, lo = c->lo;
    MEM_W16(BOOK_WORK, (uint16_t)NOTEBOOK_X); MEM_W16(BOOK_WORK + 2, (uint16_t)NOTEBOOK_Y); MEM_W16(BOOK_WORK + 4, (uint16_t)NOTEBOOK_Z);
    memcpy(regs, c->r, sizeof regs);
    c->r[29] -= 0x80;
    c->r[4] = BOOK_WORK; c->r[5] = BOOK_WORK + 8; c->r[6] = c->r[7] = 0;
    MEM_W32(c->r[29] + 16, 0); MEM_W32(c->r[29] + 20, 0);
    call_addr(c, 0x800F5888u);
    if (c->r[2]) {
        c->r[4] = MEM_R32(MEM_R32(0x8005E3C0u) + 288u) + (((MEM_R32(BOOK_WORK + 16) >> 2) - 8u) << 2);
        c->r[5] = BOOK_REC; c->r[6] = c->r[7] = 0;
        MEM_W32(c->r[29] + 16, MEM_R16(BOOK_WORK + 8)); MEM_W32(c->r[29] + 20, MEM_R16(BOOK_WORK + 12));
        call_addr(c, 0x80015EE8u);
    }
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
}
/* entry of 800C7AC0, the button to do something (a0 the player): by the book and looking its way. 1: opened */
int sprite_book_press(CPU *c) {
    uint32_t p = c->r[4];
    static const int8_t DX[4] = { 0, -1, 0, 1 }, DZ[4] = { -1, 0, 1, 0 };
    if (g_view2_run || !g_cfg.spritehire || MEM_R16(AREA_KIND) != HOUSE_KIND || p != 0x80071A00u || MEM_R16(p + 0x8A) || (MEM_R32(p + 0x6C) & (0x20801870u | 0x4000014Au))) return 0;
    int32_t dx = NOTEBOOK_X - (int32_t)MEM_R32(p + 256), dz = NOTEBOOK_Z - (int32_t)MEM_R32(p + 264);
    int d = MEM_R16(p + 56) & 3;
    if (dx * dx + dz * dz > 950 * 950 || dx * DX[d] + dz * DZ[d] <= 0) return 0;
    game_call(c, SOUND, 3, 0);
#ifdef __3DS__
    ui_sprites_open();
#endif
    mine_says("The sprites' notebook: see the screen below.");
    return 1;
}
static volatile int wanted;              /* 1 the jobs of BOARD, for so many days (0: only of who works already) */
static struct { uint8_t job[SPRITE_COUNT], mark[SPRITE_COUNT]; int days; } board;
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
int sprite_days_price(int days) { return days == 7 ? WEEK_PRICE : days == 14 ? 300 : MONTH_PRICE; }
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
    if (!n) mine_says("Choose who works, and at what.");
    else if ((int32_t)MEM_R32(MONEY) < price) { char t[48]; snprintf(t, sizeof t, "That is %dG.", price); mine_says(t); }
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
    int hour = MEM_R16(HOUR), day = MEM_R16(DATE) * 120 + MEM_R16(DATE + 2) * 30 + MEM_R16(DATE + 4);
    if (hour >= 7 && hour < 21) weather_today = MEM_R16(WEATHER);
    if (!MEM_R16(DATE + 2) && MEM_R16(0x80071A8Au) == 251 && !tea()) { MEM_W16(KEPT_TEA, (uint16_t)(MEM_R16(DATE) + 1)); mine_says("The sprites work faster all Spring!"); }       /* (the tea they give at the end of it) */
    if (++ticks & 31 || (MEM_R32(0x80071A6Cu) & 0x00800000u) || hour < 6) return;
    int hand = 0;
    for (int i = 0; i < SPRITE_COUNT; i++) hand |= under_contract(sprite(i)) && MEM_R16(sprite(i) + 184) & 4u && skill(sprite(i), 2) >= SKILLED;
    if (!hand) return;
    if (seen_day != day) {
        seen_day = day;
        for (uint32_t i = 0; i < 20; i++) { uint32_t a = 0x800749F4u + i * 184; if (MEM_R16(a)) MEM_W32(a + 52, MEM_R32(a + 52) | 6u); }     /* talked to, brushed */
        int fine = weather_today == 0 && MEM_R16(DATE + 2) != 3;
        if (bell_send_all(fine)) mine_says(fine ? "The sprites let the animals out." : "The sprites keep the animals in.");
    }
    if (hour >= 18 && in_by != day) { in_by = day; if (bell_send_all(0)) mine_says("The sprites brought the animals in."); }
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
