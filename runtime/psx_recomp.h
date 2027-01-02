/* Interface between the recompiled game code (generated sources) and the native runtime. */
#pragma once
#include <stdint.h>
#include <string.h>
#include "gte.h"
#ifdef __3DS__
#include "gte_state.h"
#endif
#include "gpu.h"

extern uint32_t g_title_draws;   /* how many times the title screen (or the logo before it) was drawn */

#if defined(__GNUC__)
#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define LIKELY(x)   (x)
#define UNLIKELY(x) (x)
#endif

typedef struct CPU {
    uint32_t r[32];
    uint32_t hi, lo;
    uint32_t sr;            /* cop0 r12 */
    uint32_t cause;         /* cop0 r13 */
    uint32_t epc;           /* cop0 r14 */
    uint32_t cur_func;      /* address of the most recently entered function (diagnostics) */
    uint64_t cycles;        /* CPU cycles elapsed since boot (approximate: 1 per instruction) */
    uint64_t next_event;    /* cycle count at which events_run() must be called */
} CPU;

typedef void (*RecompFunc)(CPU *c);
/* w0/w1: the function's first two instruction words, used to verify that the overlay
 * holding this function is the one currently resident in RAM */
typedef struct { uint32_t addr; RecompFunc fn; uint32_t w0, w1; } FuncEntry;
typedef struct {
    const char *name;
    uint32_t base, end, code_lo, code_hi;
    uint32_t ovl_id;        /* 0xFFFFFFFF for the main executable */
    int file_index;         /* A_FILE.BIN sub-file index, -1 for main */
    const FuncEntry *funcs;
    int nfuncs;
} ModuleDesc;
extern const ModuleDesc g_modules[];
extern const int g_num_modules;
/* the language of the game's text (generated, from the disc the code came from): 0 English, 1 Portuguese,
 * 2 Indonesian (tools/recomp.py GAME_LANGS) */
extern const int g_game_lang;
extern const char g_game_lang_tag[];   /* "HMBTN-LANG en" / "pt" / "id" / "de" / "es" / "ja": the launcher reads it in the exe */
#define GAME_PT (g_game_lang == 1)
#define GAME_LANG_CODE (g_game_lang_tag + 11)   /* "en", "pt", "id", "de", "es", "ja" */

extern uint8_t g_ram[0x200000];
extern uint8_t g_scratch[0x400];

/* slow paths (I/O, scratchpad, BIOS, unmapped) */
uint32_t mem_read8_slow(uint32_t a);
uint32_t mem_read16_slow(uint32_t a);
uint32_t mem_read32_slow(uint32_t a);
void     mem_write8_slow(uint32_t a, uint32_t v);
void     mem_write16_slow(uint32_t a, uint32_t v);
void     mem_write32_slow(uint32_t a, uint32_t v);

/* RAM is 2MB mirrored 4x in the first 8MB of each segment (KUSEG/KSEG0/KSEG1). */
#define RAM_HIT(a) (((a) & 0x1F800000u) == 0)

static inline uint32_t MEM_R8(uint32_t a) {
    if (LIKELY(RAM_HIT(a))) return g_ram[a & 0x1FFFFF];
    return mem_read8_slow(a);
}
static inline uint32_t MEM_R16(uint32_t a) {
    if (LIKELY(RAM_HIT(a))) { uint16_t v; memcpy(&v, g_ram + (a & 0x1FFFFE), 2); return v; }
    return mem_read16_slow(a);
}
static inline uint32_t MEM_R32(uint32_t a) {
    if (LIKELY(RAM_HIT(a))) { uint32_t v; memcpy(&v, g_ram + (a & 0x1FFFFC), 4); return v; }
    return mem_read32_slow(a);
}
static inline void MEM_W8(uint32_t a, uint32_t v) {
    if (LIKELY(RAM_HIT(a))) { g_ram[a & 0x1FFFFF] = (uint8_t)v; return; }
    mem_write8_slow(a, v);
}
static inline void MEM_W16(uint32_t a, uint32_t v) {
    if (LIKELY(RAM_HIT(a))) { uint16_t t = (uint16_t)v; memcpy(g_ram + (a & 0x1FFFFE), &t, 2); return; }
    mem_write16_slow(a, v);
}
static inline void MEM_W32(uint32_t a, uint32_t v) {
    if (LIKELY(RAM_HIT(a))) { memcpy(g_ram + (a & 0x1FFFFC), &v, 4); return; }
    mem_write32_slow(a, v);
}

int p2_drawing(void);
/* PGXP for 2D sprites placed at GTE-projected points (hooks emitted by tools/recomp.py for the
 * object projection and the sprite builders): remember the anchor's sub-pixel offset, look it
 * up when a sprite is built at that anchor, and tag the words the builder writes. */
static inline void SPRITE_ANCHOR(uint32_t x, uint32_t y, int player) {
    float px, py, w;
    if (g_sprite_tags && gte_sxy_precise(14, &px, &py, &w)) {
        float s = gte_ground_scale(px, py);
        float cx = px - (float)(int32_t)gte_read_ctrl(24) / 65536.0f, cy = py - (float)(int32_t)gte_read_ctrl(25) / 65536.0f;
        if (player == 1 && cx > -2.0f && cx < 2.0f && cy > -2.0f && cy < 2.0f)
            player = 2;                 /* at the projection centre: the camera follows the player */
        if ((player == 1 || player == 2) && g_interp) {       /* the camera of this frame: the GTE matrix projecting the player */
            int16_t r[9];
            for (int k = 0; k < 4; k++) {
                uint32_t m = gte_read_ctrl(k);
                r[2 * k] = (int16_t)m;
                r[2 * k + 1] = (int16_t)(m >> 16);
            }
            r[8] = (int16_t)gte_read_ctrl(4);
            gpu_set_camera(r, (int32_t)gte_read_ctrl(5), (int32_t)gte_read_ctrl(6), (int32_t)gte_read_ctrl(7),
                           gte_read_ctrl(26) & 0xFFFFu, (int32_t)gte_read_ctrl(24), (int32_t)gte_read_ctrl(25));
        }
        if (!g_pgxp) {                  /* widescreen without PGXP: squeezed, but not shifted */
            px = (float)(int16_t)x;
            py = (float)(int16_t)y;
        }
        gpu_sprite_anchor((int16_t)x, (int16_t)y, px - (float)(int16_t)x, py - (float)(int16_t)y, s, w, player);
    }
}
/* Widescreen: the farm draws the field objects (weeds, rocks, branches, ...) of the tiles within
 * 3600 units of the view's centre, a square made for 4:3 (800D92FC writes the tile range x0, z0,
 * x1, z1 to a; x 0..45, z 0..25): widen it like the view. */
static inline void FIELD_RANGE(uint32_t a) {
    int32_t e = (gte_widescreen_widen(3600) - 3600 + 399) / 400;
    int32_t x0 = (int32_t)MEM_R32(a) - e, z0 = (int32_t)MEM_R32(a + 4) - e;
    int32_t x1 = (int32_t)MEM_R32(a + 8) + e, z1 = (int32_t)MEM_R32(a + 12) + e;
    if (!e) return;
    MEM_W32(a, (uint32_t)(x0 < 0 ? 0 : x0));
    MEM_W32(a + 4, (uint32_t)(z0 < 0 ? 0 : z0));
    MEM_W32(a + 8, (uint32_t)(x1 > 45 ? 45 : x1));
    MEM_W32(a + 12, (uint32_t)(z1 > 25 ? 25 : z1));
}

/* Widescreen: the HUD (windows, text, portraits, HUD icons) is tagged to keep its 4:3 shape,
 * centred, while the picture is shown wide; g_hud_call is set while the HUD icon routine calls
 * the sprite builder. The clock (g_clock_draw) keeps to the right edge instead. A shadow the
 * festivals and minigames draw with that routine (g_shadow_call) takes the anchor of the
 * character's point it is drawn at, like the character. */
extern int g_clock_draw;
static inline void HUD_BEGIN(void) {
    if (g_sprite_tags) gpu_hud_begin(g_sprite_ws != 1.0f ? 1 + (g_clock_draw != 0) : 0);
}
static inline void SPRITE_BEGIN(uint32_t x, uint32_t y) {
    if (g_menu_tile && g_sprite_ws != 1.0f) { if (g_sprite_tags) gpu_menu_begin(g_menu_tile); }
    else if (g_shadow_call) { if (g_sprite_tags) gpu_sprite_begin(g_shadow_x, g_shadow_y); }
    else if (g_hud_call && g_sprite_ws != 1.0f) HUD_BEGIN();
    else if (g_sprite_tags) gpu_sprite_begin((int16_t)x, (int16_t)y);
}
/* The field's item drawing: an item lying on or thrown to the ground (g_item_call) is drawn at its
 * projected point, so it takes that anchor; what the player holds (g_held_call) follows the
 * player's anchor; other items (menu icons) aren't tagged. */
static inline void ITEM_BEGIN(uint32_t x, uint32_t y) {
    if (g_item_call && g_sprite_tags) gpu_sprite_begin((int16_t)x, (int16_t)y);
}
static inline void HELD_BEGIN(void) {
    if (g_sprite_tags && !g_item_call) gpu_held_begin(g_held_call ? 1 + p2_drawing() : 0);
}
static inline void SPRITE_ALIAS(uint32_t ax, uint32_t ay, uint32_t bx, uint32_t by) {
    if (g_sprite_tags) gpu_sprite_alias((int16_t)ax, (int16_t)ay, (int16_t)bx, (int16_t)by);
}
static inline void SPRITE_TAG(uint32_t a) {
    if (g_sprite_tags && RAM_HIT(a)) gpu_sprite_tag(a, MEM_R32(a & ~3u));
}

/* SWC2 of a screen XY register (SXY0-2/SXYP): the store, plus tagging the word with the
 * precise position for PGXP (upscaled display only; the game sees a plain store) */
static inline void PGXP_SWC2(uint32_t a, int reg) {
    uint32_t v = gte_read_data(reg);
    MEM_W32(a, v);
    if (g_pgxp && RAM_HIT(a)) {
        float x = 0, y = 0, w = 0;
        int ok = gte_sxy_precise(reg, &x, &y, &w);
        gpu_pgxp_store(a, v, ok, x, y, w);
    }
}

/* unaligned load/store (little endian R3000A semantics) */
static inline uint32_t psx_lwl(uint32_t addr, uint32_t cur) {
    uint32_t w = MEM_R32(addr & ~3u);
    switch (addr & 3) {
    case 0: return (cur & 0x00FFFFFFu) | (w << 24);
    case 1: return (cur & 0x0000FFFFu) | (w << 16);
    case 2: return (cur & 0x000000FFu) | (w << 8);
    default: return w;
    }
}
static inline uint32_t psx_lwr(uint32_t addr, uint32_t cur) {
    uint32_t w = MEM_R32(addr & ~3u);
    switch (addr & 3) {
    case 0: return w;
    case 1: return (cur & 0xFF000000u) | (w >> 8);
    case 2: return (cur & 0xFFFF0000u) | (w >> 16);
    default: return (cur & 0xFFFFFF00u) | (w >> 24);
    }
}
static inline void psx_swl(uint32_t addr, uint32_t v) {
    uint32_t a = addr & ~3u, w = MEM_R32(a);
    switch (addr & 3) {
    case 0: w = (w & 0xFFFFFF00u) | (v >> 24); break;
    case 1: w = (w & 0xFFFF0000u) | (v >> 16); break;
    case 2: w = (w & 0xFF000000u) | (v >> 8); break;
    default: w = v; break;
    }
    MEM_W32(a, w);
}
static inline void psx_swr(uint32_t addr, uint32_t v) {
    uint32_t a = addr & ~3u, w = MEM_R32(a);
    switch (addr & 3) {
    case 0: w = v; break;
    case 1: w = (w & 0x000000FFu) | (v << 8); break;
    case 2: w = (w & 0x0000FFFFu) | (v << 16); break;
    default: w = (w & 0x00FFFFFFu) | (v << 24); break;
    }
    MEM_W32(a, w);
}

static inline void psx_div(CPU *c, uint32_t n, uint32_t d) {
    int32_t sn = (int32_t)n, sd = (int32_t)d;
    if (sd == 0) { c->hi = n; c->lo = (sn >= 0) ? 0xFFFFFFFFu : 1u; }
    else if (n == 0x80000000u && sd == -1) { c->hi = 0; c->lo = 0x80000000u; }
    else { c->lo = (uint32_t)(sn / sd); c->hi = (uint32_t)(sn % sd); }
}
static inline void psx_divu(CPU *c, uint32_t n, uint32_t d) {
    if (d == 0) { c->hi = n; c->lo = 0xFFFFFFFFu; }
    else { c->lo = n / d; c->hi = n % d; }
}

/* control flow / system */
void call_addr(CPU *c, uint32_t addr);                         /* indirect call or tail jump */
void jumptable_miss(CPU *c, uint32_t site, uint32_t target);
void psx_syscall(CPU *c, uint32_t pc);
void psx_break(CPU *c, uint32_t pc, uint32_t code);
void psx_invalid(CPU *c, uint32_t pc, uint32_t word);
uint32_t cop0_read(CPU *c, int r);
void cop0_write(CPU *c, int r, uint32_t v);
void cop0_rfe(CPU *c);
void events_run(CPU *c);

extern int g_trace_calls;
/* CPU overclock: the cost of the compiled code in CPU cycles, scaled by g_cycle_scale/256
 * (256 = the console's speed). Video, audio, CD and timers keep the console's clock. */
extern uint32_t g_cycle_scale;
#define CYC(n) ((uint32_t)(((n) * g_cycle_scale) >> 8))
/* saveload overlay hooks (memcard.c): answer the memory card slot menu for the player */
uint32_t memcard_slot_menu(uint32_t result, int loading);
void memcard_slot_visit(void);
int memcard_slot_auto(void);
uint32_t memcard_diary_menu(uint32_t result, int loading);
uint32_t memcard_text(uint32_t text);
/* quickui.c: skip the waits of menus and windows */
void quick_window(uint32_t ra, uint32_t counter, uint32_t steps);
uint32_t quick_fade(uint32_t ticks);
void quick_text(void);
void quick_text_walked(uint32_t next, uint32_t inserted);
int quick_text_wait_kept(uint32_t ra);
int quick_music_held(void);
void quick_bag_filter(void);
/* p2.c: a second farmer, drawn by the player's drawing routine */
void p2_draw(CPU *c);
void p2_tick(CPU *c);
void savestate_point(CPU *c);     /* the top of the game's frame loop (80011C80): a save state is made / put back (savestate.c) */
void machine_farm_frame(CPU *c);  /* the farm's frame begins: the second machine parks / is taken up (machine.c) */
int p2_way_out(CPU *c);           /* p2.c: the second machine's farmer 2 does not leave the farm */
void p2view_frame(CPU *c);      /* entry of the farm's frame: run once more for farmer 2's window (p2view.c) */
extern int g_view2_run;         /* ... while that run goes */
void p2_tick_begin(void);
void cheats_tick(void);
uint32_t race_tile_left(uint32_t x, int w);     /* fixes.c: the races in the wide picture */
uint32_t race_line_seen(uint32_t from_middle, uint32_t seen);
uint32_t farm_score_berries(uint32_t score);    /* fixes.c: the summary page's farm score */
void first_house_cabinet(void);                 /* ... the first house's boxes open the cabinet */
void small_draw_room(void);                     /* ... more room for the 2D drawing */
void names_open(CPU *c);                      /* names.c: the naming screen opened ... */
void names_buttons(CPU *c);                   /* ... and its buttons read: Select picks a random name */
void names_question(CPU *c);                  /* ... and "is this right?" */
void names_date_buttons(CPU *c);              /* the birthday's buttons read ... */
void names_date_question(CPU *c);             /* ... and its question's */
void names_text(CPU *c);                      /* a text asked for: the question kept in place of the help */
void names_hold(CPU *c);                      /* the text's frame: a naming's question is left in its window ... */
void names_held(void);
int names_stays(uint32_t ra);                 /* ... which is not closed for the next text */
extern int g_names_below;                     /* the naming and birthday screens are on another screen: not drawn here */
#define names_unseen(ra) (g_names_below && (ra) - 0x80023060u < 0x14A0u)
void stamina_window(CPU *c);                    /* fixes.c: the stamina under the clock */
void stamina_glyph_seen(CPU *c);
int ja_unpack(CPU *c);                           /* japanese.c: the Japanese disc's font (--lang ja) */
int ja_glyph(CPU *c);
int ja_advance(void);
uint32_t ja_clock(uint32_t buf, uint32_t x);
uint32_t clock_colon_x(uint32_t x);
void ja_macro(uint32_t str);
void ja_page_title(CPU *c);                      /* japanese.c: the shipments and income pages' titles */
void friends_glyph_seen(CPU *c);                 /* friends.c: the town's friendships page */
uint32_t friend_title(CPU *c, uint32_t text);
void friend_title_drawn(void);
uint32_t friend_next_wrap(uint32_t lt);
uint32_t friend_prev_wrap(uint32_t page);
uint32_t friend_page(CPU *c, uint32_t routine);
void stamina_glyph_others(int on);               /* fixes.c: the port's own letters drawn */
void birthday_marks(CPU *c);                     /* friends.c: birthdays on the calendar */
void birthday_text_asked(CPU *c);
void birthday_text_loaded(void);
void gift_liked(void);                                  /* gifts worth nothing not taken (giftback.c) */
uint32_t gift_sprite(uint32_t like, int today, uint32_t sprite, int item);
void gift_text_loaded(void);
void hud_fade_anchor(int x, int y, int kind);     /* fixes.c: the clock see-through over the farmer */
void hud_fade(CPU *c, uint32_t flag);
void clock_begin(CPU *c);
extern int g_hide_clock;                          /* fixes.c: the clock isn't drawn */
void clock_window(CPU *c);
void clock_window_done(CPU *c);
extern int g_clock_draw;                          /* fixes.c: the clock routine is building */
int p2_stamina(int16_t *now, int16_t *most, int16_t *tired);   /* p2.c: farmer 2's, for its window */
uint32_t crop_walk_mask(CPU *c, uint32_t mask, uint32_t why, uint32_t player, uint32_t sp);   /* ... walking through crops (and running through animals) */
uint32_t crop_walk_solid(CPU *c, uint32_t solid, uint32_t query, uint32_t record, uint32_t cls);
int item_picture_from_disc(CPU *c);              /* fixes.c: an item's picture from the disc */
uint32_t bulk_food_yes(CPU *c, uint32_t answer); /* ... bulk food at the shops */
int bulk_food_state(CPU *c);
void bulk_wine_item(uint32_t item);                /* ... and at the winery */
uint32_t bulk_wine_pay(CPU *c, uint32_t minus_price);
uint32_t bulk_wine_text(uint32_t text);
uint32_t bulk_wine_next(uint32_t next);
int bulk_wine_state(CPU *c);
uint32_t bell_heard(CPU *c, uint32_t roll);      /* bell.c: the bell herds the animals */
void bell_sent(CPU *c);
uint32_t bell_keep_going(CPU *c, uint32_t near);
void bell_through(CPU *c);
uint32_t horse_kind(uint32_t kind);              /* horse.c: riding off the farm */
uint32_t horse_way(uint32_t to);
void horse_moved(CPU *c);
void shed_rocks(void);
int shed_hammer_outside(CPU *c);
void horse_scene_asked(CPU *c);
void horse_scenes_kept(void);
void horse_sends(void);
int horse_over_scenes(void);
uint32_t horse_door(CPU *c, uint32_t faces);
int horse_waits(CPU *c);
int horse_whistled(uint32_t what);
void horse_speed(CPU *c);
int  sprinkler_stands(uint32_t hand);            /* sprinkler.c */
int  sprinkler_hit(CPU *c);
void sprinkler_night(void);
void crops_tick(void);                           /* crops.c */
uint16_t crop_colour(int kind, uint16_t c);
void crops_forget(void);
uint32_t crop_looks(uint32_t id);
uint32_t crop_seeds(uint32_t tool);
uint32_t crop_picture(uint32_t n);
void crops_talk_start(uint32_t villager, uint32_t player);
void crops_text_loaded(void);
void crops_text_tick(CPU *c);
void crops_menu_answered(uint32_t answer);
int  mine_give_tool(int id);
int  own_picture(uint32_t rec, uint32_t data, const uint8_t *dots, int foot, const uint16_t *pal, int x, int y, int pal_y);
void sprinkler_draw(CPU *c);
void sprinkler_talk_start(uint32_t villager, uint32_t player);
void sprinkler_text_loaded(void);
void sprinkler_text_tick(CPU *c);
void sprinkler_menu_answered(uint32_t answer);
void horse_look(void);
#define HORSE_BOX 0x8001D180u                    /* horsebox.c: 8 places of 6 bytes, 1 the bigger bag, its mark (the game's instructions, which nothing reads) */
#define HORSE_PLACES 8u
#define HORSE_BIG (HORSE_BOX + 48u)
#define HAD_BASKET (HORSE_BOX + 50u)     /* he has carried a basket once */
int horse_bag_places(void);
void horse_bag_take(int16_t item, uint16_t more, int n);
void horse_shelf(CPU *c);
int horse_shelf_press(CPU *c);
uint32_t horse_shelf_as(uint32_t item);
uint32_t horse_shelf_drawn(uint32_t item);
uint32_t horse_shelf_picture(uint32_t rec);
void horse_bag_bought(CPU *c);
void horse_text_loaded(void);
uint32_t shipbin_bag_title(uint32_t a2);
int horse_ridden(void);
int bag_button(CPU *c);
int horse_takes_basket(CPU *c);
void horse_fresh(void);
void horse_box_tick(void);
void horse_box_ours(void);
void horse_box_at_bin(CPU *c);
void horse_card_save(void);
void horse_card_load(void);
int horse_by(void);                              /* he stands by it, off its back (horse.c) */
int horse_box_press(CPU *c, uint32_t pressed);   /* shipbin.c: the baskets' menu, a thing thrown to it, the bin */
int horse_box_throw(CPU *c);
int horse_box_take(int item);
int horse_hit(CPU *c);
void horse_box_ship(CPU *c);
void horse_tick(CPU *c);
void horse_night(void);
void bell_tick(void);
int bell_leading(void);
void bell_rung(CPU *c);                          /* ... animalcare: the ones that hear come to the player, by path.c */
void bell_speed(CPU *c);
uint32_t bell_no_rest(CPU *c, uint32_t draw);
void path_to(uint32_t rec, int32_t x, int32_t z);
void path_tick(CPU *c);
int path_way(uint32_t rec, int32_t speed, int32_t every, int32_t *calls);
void animal_brushed(uint32_t a);                 /* animals.c: brushing and old age */
uint32_t animal_age(CPU *c, uint32_t a, uint32_t age, int last);
uint32_t animal_of_age(uint32_t flag);
void animals_night(void);
void crop_walk_slow(CPU *c);                     /* fixes.c: slowcrops */
#define BELL_WALKERS 30                          /* the 20 cows and sheep, the 10 chickens */
void animal_marks(CPU *c);                       /* marks.c: the cares left over the animals */
void horse_talked(CPU *c);                       /* marks.c: the day the horse was talked to */
void mail_mark(CPU *c);                          /* marks.c: an envelope over the mailbox */
void egg_mark_menu(CPU *c);                      /* marks.c: the egg's quality on its picture (eggmarks) */
void egg_mark_window(CPU *c);
int bell_walker(uint32_t rec);                   /* an animal the bell leads: its number, else -1 */
uint32_t jukebox_song(uint32_t song);            /* jukebox.c: the farm's music, as chosen (F7) */
uint32_t sprite_talked(CPU *c, uint32_t flags);  /* sprites.c: the sprites hired through the Chef */
uint32_t sprite_friendship(CPU *c, uint32_t friendship);
uint32_t sprite_spring(uint32_t talks);
void sprite_menu(CPU *c);
uint32_t sprite_days_answer(CPU *c, uint32_t answer);
void sprite_hired(CPU *c);
void sprite_text_loaded(void);
void sprite_text_tick(CPU *c);
void sprite_talk_text(CPU *c);
void sprite_menu_answered(CPU *c, uint32_t answer);
void sprite_night(CPU *c);
void sprite_update(CPU *c);
void sprite_pick_from(CPU *c);
int sprite_pick_bed(CPU *c);
uint32_t sprite_walk_way(CPU *c, uint32_t way);
void sprite_face_bed(CPU *c);
uint32_t bulk_food_pay(CPU *c, uint32_t minus_price);
uint32_t greenhouse_storm(uint32_t breaks);
uint32_t wild_dog_mark(uint32_t mark);
int wild_dog_skip(CPU *c);
uint32_t season_icon_x(CPU *c, uint32_t season, uint32_t x);
uint32_t season_name_x(uint32_t season, uint32_t x);
uint32_t gh_addr(uint32_t a);                    /* greenhouse.c: the bigger greenhouse */
int gh_field_at(CPU *c);
uint32_t gh_row_ok(uint32_t y, uint32_t ok);
uint32_t gh_draw_row_ok(uint32_t y, uint32_t ok);
int gh_world_field(CPU *c);                      /* ... the wide greenhouse's new columns */
int gh_bed_pos(CPU *c);
void gh_draw_pos(CPU *c);
uint32_t gh_paint_slot(CPU *c, uint32_t slot);
int gh_field_ok(CPU *c);                         /* ... a field to work in its rows */
void gh_clear_wide(int stage);
void gh_bed_xz(int i, int32_t *x, int32_t *z);
uint32_t gh_fields(uint32_t n);
void gh_night_rows(CPU *c);
void gh_clear(void);
void gh_walk_area(void);
void gh_tool_target(CPU *c);                     /* a tool's step across the wide greenhouse */
void gh_floor_paint(CPU *c);
void gh_model(CPU *c);
void gh_card_save(void);
void gh_card_load(void);
void summit_sky(CPU *c);                         /* widescreen: the summit's sky past its ends */
void platform_picture_drawn(void);               /* widescreen: a flashback picture (4:3) was drawn */
void build_offer(CPU *c);                        /* buildorder.c: the carpenter's building order */
void build_text_loaded(void);
void build_menu_answered(uint32_t line);
void build_started(CPU *c);
uint32_t build_night(CPU *c, uint32_t first);
uint32_t build_next(uint32_t next);
uint32_t build_price(uint32_t at, uint32_t v);
uint32_t build_label(uint32_t name);
int build_has(int bit);              /* the sturdy (1) / bigger (2) greenhouse paid for */
uint32_t build_owned(void);          /* the greenhouse's works done (with buildorder) */
uint32_t farm_area_size(uint32_t entry, uint32_t size);   /* farmmix.c: the farm outside as built */
void farm_area_loaded(uint32_t entry);
void build_card_save(void);
void build_card_load(void);      /* fixes.c: the greenhouse stands through the storms */
uint32_t bulk_feed_most(CPU *c, uint32_t most);   /* ... and fodder / chicken feed up to 999 */
uint32_t egg_reach(uint32_t half, uint32_t item);       /* eggs picked up from wider (eggreach) */
void race_form(CPU *c);                                 /* closer horse races (fairrace) */
void fish_window(CPU *c);                               /* easier fishing (easyfish) */
uint32_t fish_wait(uint32_t wait);
void fish_bite(CPU *c);
uint32_t between_call(CPU *c, uint32_t func, uint32_t a0, uint32_t a1);     /* a routine called from a hook: every register kept */
int pile_amount_asked(int *n, int *most);              /* a storage menu asks how many of a pile */
void fish_item(CPU *c);
uint32_t fish_caught(uint32_t item);
/* items the game never had (newitems.c) */
#define NEW_ITEM 19030u
enum { ITEM_ELLI_LEAVES, ITEM_BLACK_GRASS, ITEM_MYTHIC_STONE, ITEM_TELEPORT_STONE, ITEM_GODDESS_GEM, ITEM_KAPPA_GEM, ITEM_GODDESS_JEWEL, ITEM_KAPPA_JEWEL,
       ITEM_PINK_DIAMOND, ITEM_ALEXANDRITE, ITEM_DIAMOND, ITEM_EMERALD, ITEM_RUBY, ITEM_TOPAZ, ITEM_PERIDOT, ITEM_FLUORITE, ITEM_AGATE, ITEM_AMETHYST,
       ITEM_SAND_ROSE, ITEM_MOON_STONE,
       ITEM_EGG_P, ITEM_EGG_X, ITEM_MAYO_P, ITEM_MAYO_X, ITEM_MILK_P, ITEM_MILK_X, ITEM_CHEESE_P, ITEM_CHEESE_X, ITEM_WOOL_P, ITEM_WOOL_X, ITEM_YARN_P, ITEM_YARN_X, ITEM_SPRINKLER_1, ITEM_SPRINKLER_2, ITEM_SPRINKLER_3, ITEM_PIRATE_TREASURE, ITEM_FISH_FOSSIL,
       ITEM_ADZUKI_SEEDS, ITEM_CHILI_SEEDS, ITEM_SUNSWEET_SEEDS, ITEM_ADZUKI, ITEM_CHILI, ITEM_SUNSWEET,
       ITEM_STONE_POST, ITEM_BROKEN_POST, ITEM_GIANT, ITEM_MYSTRILE_BELL, ITEM_HORSE_BAG, NEW_ITEMS };
/* the animals' products of the two best grades (products.c) */
#define PRIZE_HOURS 600
uint32_t product_like(uint32_t item);      /* the golden one it is like; any other item: itself */
uint32_t product_grade(CPU *c, uint32_t animal, uint32_t item);
void product_made(uint32_t to, uint32_t of);
void product_egg_laid(CPU *c, uint32_t item);
uint32_t vase_takes(uint32_t item);
uint32_t vase_gives(uint32_t item);
void vase_drawn(uint32_t flower);
void product_born(uint32_t of, uint32_t young, int golden);
uint32_t product_egg_id(uint32_t item);
uint32_t product_egg_draw(uint32_t item);
uint32_t product_egg_picture(uint32_t rec);
int item_has_art(int id);
void sprite_held(CPU *c);
void products_tick(void);
void title_logo(CPU *c);                   /* the title's logo on its way to the video memory (newitems.c) */
#define NEW_RECIPES 5
int recipe_on(int r);
int stacks_left(void);                       /* piles in the rucksack or something in the box: bagstack can't go off yet (mine.c) */
extern const uint16_t new_recipes[NEW_RECIPES][6];     /* the dish's place among the new items, what it is made of (newitems.c) */
void products_prize(void);
int egg_kind(int id);                       /* 0 a golden egg, 1 a P's, 2 an X's (bestgoods); -1 */
void egg_colours(int kind, const uint16_t *from, uint16_t *to);
int  products_farm(CPU *c);                /* debugmode: how many animals were added; ready again; gone */
void products_ready(CPU *c);
int  products_gone(void);
int  pasture_hours(uint32_t animal);
void pasture_card_save(void);
void pasture_card_load(void);
/* the basket as a box of 8 places (shipbin.c) */
int  basket_box(void);
int  basket_carried(void);
int  basket_places(void);
int  basket_menu(void);                    /* its menu is up */
void basket_ask(void);
int  basket_throw_in(CPU *c);
int  basket_ship(CPU *c);

int item_is_new(int id);
void item_paint(int id, uint8_t *b);        /* the 2048 bytes of that picture made its own */
const char *item_new_name(int id);
const char *item_new_text(int id);
void new_items_tick(void);
uint32_t item_picture_at(uint32_t at);
uint32_t item_text_at(uint32_t file, uint32_t at);
uint32_t item_pieces(uint32_t more, uint32_t next);
void menu_picture_places(uint32_t rec, uint32_t at);
uint32_t item_piece(uint32_t first);
void new_item_sector(uint32_t lba, uint8_t *raw);
#define NEW_ITEM_BEYOND 400000u                  /* sectors past the end of every disc */
int  new_item_beyond(uint32_t lba, uint8_t *raw);
int new_item_cooked(CPU *c);
int new_dish_name(CPU *c);
int item_icon(int id);                     /* whose picture a thing has: a mayonnaise's is a jar's (bestgoods) */
uint32_t new_item_sprite_likes(uint32_t like, uint32_t sprite, int item);
void new_items_renumber(void);
/* the mines of 255 floors and what comes with them (mine.c) */
enum { TELEPORT_SPRING_MINE = 15, TELEPORT_LAKE_MINE = 16, TELEPORT_PLACES = 17 };
/* minewide.c: a wider floor; its place (801A8000: mark, w, h, the floor + 1; +16 the squares, +416 what was dug) */
#define MINE_WIDE 0x801A8000u
int mine_widen(int w, int h, int key);
int mine_is_wide(int key);
int mine_which_square(CPU *c);
int mine_ladder_asked(CPU *c);
int mine_repaint(void);
int mine_wide_dig(CPU *c);
int mine_dig_item(CPU *c);
enum { DEBUG_FULL = 1, DEBUG_JEWELS, DEBUG_STONES, DEBUG_SPRING, DEBUG_LAKE, DEBUG_FLOOR_1, DEBUG_FLOOR_10, DEBUG_FLOOR_50, DEBUG_SPECIAL, DEBUG_SEASON, DEBUG_FORGET, DEBUG_REST, DEBUG_HOUSE, DEBUG_FOOD, DEBUG_BLESS, DEBUG_PRIZE, DEBUG_GOODS, DEBUG_BASKET, DEBUG_ANIMALS, DEBUG_READY, DEBUG_NO_ANIMALS,
       DEBUG_GIANT, DEBUG_CART, DEBUG_RIPE, DEBUG_SHED, DEBUG_STORM, DEBUG_HORSE, DEBUG_BAG, DEBUG_BELL, DEBUG_ORES, DEBUG_GREG, DEBUG_PIT, DEBUG_FINDS, DEBUG_SPRITES, DEBUG_SKILL, DEBUG_TEA, DEBUG_WEATHER, DEBUG_FIELD, DEBUG_DAY, DEBUG_TEN, DEBUG_WIDE,
       DEBUG_LUCKY = 1 << 8, DEBUG_FREE = 1 << 9, DEBUG_LADDERS = 1 << 10, DEBUG_TELEPORT = 1 << 11, DEBUG_SURE = 1 << 12 };     /* from 1 << 8: on or off */
/* what mine.c keeps on the card for the others: halfwords in its S (0x8001C400) */
#define KEPT_GIANT 0x8001C422u           /* 1 + the day a giant crop was first there (giant.c) */
#define KEPT_BELL 0x8001C424u            /* 1 + the day the Mystrile bell is ready (villagers.c) */
#define KEPT_GIANTS 0x8001C426u          /* how many were sold */
#define KEPT_STONE 0x8001C428u           /* in the shed (shed.c) */
#define KEPT_TEA 0x8001C42Au             /* 1 + the year of the spring the sprites had their tea with all (sprites.c) */
int item_dots(int id, uint8_t *whole, uint16_t *pal);
int mine_tool_there(int id);
int mine_free_of_rules(void);
int mine_sure(void);
void sprite_debug(int what);
#define KEPT_VASE 0x8001C42Eu            /* 1 the vase's flower is a sunsweet (crops.c) */
#define KEPT_CREW 0x8001C42Cu            /* a bit a sprite: it clears the field (sprites.c) */
typedef struct { int which, friendship, ready, skill[3], job, days; } SpriteLine;      /* job 0 none, 1 harvest, 2 water, 3 animals, 4 clear */
SpriteLine sprite_line(int i);
void basket_reach(CPU *c);
int sprite_board_done(void);
int sprite_days_price(int days);
void sprite_board_job(int i, int job);
void sprite_board_hire(const uint8_t *job, int days);
void sprite_tick(CPU *c);
int sprite_harvests(CPU *c);
void sprite_waters(CPU *c);
int sprite_picks(CPU *c);
void sprite_ships(CPU *c);
int sprite_gathers(CPU *c, uint32_t at);
int sprite_feeds(CPU *c);
void sprite_away(CPU *c);
void sprite_loads_fresh(void);
int bell_send_all(int out);
void sprite_book_draw(CPU *c);
void post_sinks(int field, int col, int row, int broken);
int sprite_book_press(CPU *c);
void ui_sprites_open(void);
int crop_product(int id, int *ripe);
void giant_before(void);
void giant_night(void);
void giant_tick(CPU *c);
void giant_draw(CPU *c, uint32_t field);
void giant_script(void);
void giant_text_loaded(void);
int giant_debug(int what);
int own_picture_sized(uint32_t rec, uint32_t data, const uint8_t *from, int w, int h, const uint16_t *pal, int x, int y, int pal_y);
int shed_open(CPU *c);
int shed_menu(void);
int shed_number(CPU *c);
void shed_menu_open(CPU *c);
int shed_hammer(CPU *c);
void shed_rot(CPU *c);
void shed_add(int n);
uint32_t shed_enough(uint32_t lumber);
void shed_paid(uint32_t work);
void shed_prices(void);
int build_work_offered(void);
int shed_stone(int work);
int shed_wood(int work);
void shed_debug(int what);
void people_talk_start(uint32_t villager, uint32_t player);
void people_text_loaded(void);
void people_menu_answered(uint32_t answer);
void people_debug(int what);
int bell_is_mystrile(void);
void bell_for_whistle(CPU *c);
uint32_t bell_not_whistle(uint32_t sound);
uint32_t bell_tool(uint32_t place);
uint32_t bell_what(uint32_t what);
void mine_reset(void);
void mine_says(const char *s);
void mine_down(void);
void mine_built(void);
void mine_draw(CPU *c);
int mine_solid(CPU *c);
int mine_no_dig(void);
int mine_dig_at(CPU *c);
uint32_t mine_ladder_here(uint32_t roll_says);
int mine_dig_item(CPU *c);
uint32_t mine_item_known(uint32_t known, uint32_t id);
int mine_hammer(CPU *c);
uint32_t mine_hammer_gave(uint32_t v);
void mine_thrown(uint32_t item);
void mine_tool_used(int tool);
const char *mine_carter(int tool);
void mine_tick(void);
int mine_on(void);
int mine_floor(void);
void mine_card_save(void);
void mine_card_load(void);
void forge_talk_start(uint32_t villager, uint32_t player);
void forge_text_loaded(void);
void forge_menu_answered(uint32_t answer);
uint32_t forge_script(uint32_t yes, uint32_t at);
int bag_count(int id);
int teleport_ready(void);
const char *teleport_to(int place);                     /* NULL, or why not */
void debug_do(int what);
uint32_t debug_flags(void);
int curse_state(int tool);                              /* curse.c, by the tool (0 the sickle .. 5 the rod) */
int curse_tool(int id);
void curse_set(int tool, int state);
int curse_all_blessed(void);
int curse_find(int tool, int any);                      /* 1 = it is cursed now */
void ui_said(const char *s);                            /* 3ds/ui.c */
int ui_item_x(void);
void new_item_try(void);
void curse_tick(void);                                  /* the cursed hammer (bigmine, curse.c) */
void curse_dig(CPU *c);
uint32_t curse_cost(uint32_t cost);
int curse_switch(void);
int curse_menu_move(CPU *c);
int curse_window_move(CPU *c);
int curse_holds(void);
int curse_of(int tool);
int curse_in_hand(void);
uint32_t curse_charge(uint32_t level);
uint32_t curse_pose(uint32_t tool);
enum { CURSE_NONE, CURSED, BLESSED, MYTHIC };
uint32_t curse_tires(uint32_t tired);
uint32_t curse_giving_up(uint32_t past);
void curse_charging(CPU *c);
void curse_smash(CPU *c);
int curse_squares(CPU *c);
uint32_t curse_power(uint32_t power);
uint32_t curse_rod(uint32_t id);
uint32_t curse_rod_cost(uint32_t cost);
uint32_t curse_roll(CPU *c, uint32_t roll);
uint32_t curse_catch(uint32_t item);
void curse_try_next(void);
int curse_glow(void);
int curse_rod_colours(uint16_t *three);
uint32_t curse_shade(uint32_t c, int glow, int which);
void curse_pictures_loaded(void);
void curse_thin(uint16_t *pal, int state, int trail);
const uint16_t *curse_cel(int set, int picture, int glow, uint16_t *pal, int *w, int *h);
int curse_can_most(int id);
uint32_t curse_filled(uint32_t most);
uint32_t curse_pours(uint32_t had, uint32_t left);
int curse_icon(int id, uint16_t *out);
void curse_talk_start(uint32_t villager, uint32_t player);
void curse_text_loaded(void);
enum { CURSE_FOUND = 1, CURSE_STUCK, CURSE_REFUSED, CURSE_NOW };       /* CURSE_NOW + its state */
void curse_said(int what);                              /* 3ds/ui.c: a note on the bottom screen */
void mine_dig_spot(CPU *c);                             /* the whole mine floor digs (minedig) */
uint32_t mine_ladder_roll(uint32_t below);
uint32_t bag_stack_full(CPU *c, uint32_t last);        /* piles in the rucksack (bagstack) */
uint32_t bag_stack_put(CPU *c, uint32_t places);
void bag_stack_take(CPU *c);
int bag_stack_move(CPU *c);
void bag_stack_pictures(void);                          /* the carried pictures as many as the places again */
uint32_t bag_stack_menu_number(uint32_t kind, uint32_t e);
int bag_stack_window(CPU *c);
uint32_t bag_stack_window_number(uint32_t kind, uint32_t e);
int pile_amount_input(CPU *c);                         /* how many of a pile (pileamount) */
void pile_amount_draw(CPU *c);
int pile_amount_number(CPU *c);
void pile_window_input(CPU *c);
void pile_window_restore(void);
void pile_window_draw(CPU *c);
int ship_bin_refuses(CPU *c, int32_t fs, int32_t ts, int32_t fp, int32_t tp);
void x_look_end(void);
int door_reach(CPU *c);                                /* X doors taken from wider (doorreach) */
int door_box(uint32_t e, int32_t box[4]);              /* a door event's box, wider with doorreach */
void outfit_player_built(CPU *c);                     /* outfit.c: the overalls in another colour */
int outfit_valid(int n);
void outfit_talk_start(uint32_t villager, uint32_t player);    /* ... sold by Anna (outfitshop) */
void outfit_text_loaded(void);
void outfit_text_tick(CPU *c);
void outfit_menu_answered(CPU *c, uint32_t answer);
uint32_t talk_put_words(uint32_t at, const char *s);    /* sprites.c: a text of ours */
uint32_t talk_put_number(uint32_t at, int v);
uint32_t talk_put(uint32_t at, uint16_t h);
void talk_load_arrows(void);
uint32_t talk_game_call(CPU *c, uint32_t at, uint32_t a0, uint32_t a1);
uint32_t fridge_menu_places(uint32_t n);                 /* fridge.c: the big fridge (bigfridge) */
uint32_t fridge_menu_page(uint32_t base, uint32_t a);
uint32_t fridge_menu_place(uint32_t a);
void fridge_menu_tidied(void);
uint32_t fridge_cook_tab_ok(uint32_t v);
uint32_t fridge_cook_last_tab(uint32_t v);
uint32_t fridge_cook_addr(uint32_t a);
int fridge_tv_skip(void);
uint32_t fridge_tv_state(uint32_t v);
uint32_t fridge_tv_show(uint32_t v);
int fridge_tv_seen_now(void);
uint32_t fridge_phone_pick(uint32_t v);
uint32_t fridge_phone_text(uint32_t a0, uint32_t s1);
int fridge_phone_buy(CPU *c);
void fridge_text_loaded(void);
void text_write(uint32_t addr, uint32_t max, const char *s);   /* fridge.c: the port's words in the game's glyphs */
uint32_t shipbin_title(uint32_t a3);     /* shipbin.c: the storage menu's title, the bin's name */
void text_put_own(const char *s);       /* fridge.c: the port's words over the text just loaded */
void shipbin_text_loaded(void);         /* shipbin.c: the bin's question over the cabinet's */
int fridge_zack_new(CPU *c);
int fridge_zack_cond(CPU *c);
void fridge_zack_start(uint32_t ev);
int fridge_zack_give(CPU *c);
void fridge_text_tick(void);
void fridge_card_save(void);
void fridge_card_load(void);
int fridge_tv_day(void);
int fridge_tv_seen(void);
uint32_t fridge_page_digits(uint32_t v);
uint32_t fridge_page_x(uint32_t x);
uint32_t fridge_count_digits(uint32_t v, uint32_t n);
uint32_t fridge_tab_digits(uint32_t v);
uint32_t fridge_tab_x(uint32_t x);
int ship_reach(CPU *c);                                /* a thrown item falling near a shipping bin */
int ship_bin_at(CPU *c, int32_t x, int32_t y, int32_t z);  /* a shipping bin's top at that point */
void ship_bin_shipped(CPU *c);                         /* the shipping bin that opens (shipopen, shipbin.c) */
void ship_bin_basket(CPU *c);
void ship_bin_basket_in(void);
int ship_bin_open(CPU *c);
int ship_bin_move(CPU *c);
int ship_bin_kind(CPU *c);
void ship_bin_tick(CPU *c);
void p2_menu_vram_keep(void);                         /* p2.c: the storage menus' corner of VRAM outside */
void p2_menu_vram_back(void);
void edge_fill(CPU *c);                                /* widescreen: the ground past the area's edge */
uint32_t sprite_spot_z(uint32_t z, uint32_t actor);    /* ... the yellow sprite off the chair */
void p2_tick_end(void);
int p2_faint_skipped(void);
int p2_sfx_quiet(void);
extern int g_sfx_quiet;
int p2_thrown(CPU *c);
int p2_trade_move(CPU *c);
int p2_trading(void);
int p2_trade_kind(CPU *c);
int p2_bump(CPU *c);
uint32_t p2_x_target(uint32_t kind);
void trace_func(CPU *c, uint32_t addr);

/* What the 3DS does without running the game's code turn by turn, with the same result: waits
 * (sched.c, sio.c), and the polygons of a model (gte.c). Elsewhere that code runs as it is. */
#ifdef __3DS__
void sio_poll_skip(CPU *c, uint32_t addr, uint32_t mask, uint32_t turn);
void timer2_wait_skip(CPU *c);
void timer2_ack_skip(CPU *c);
void vsync_wait_skip(CPU *c);
void model_run(CPU *c, int kind);
#define SIO_SKIP(c, addr, mask) sio_poll_skip(c, addr, mask, CYC(9))
#define TIMER2_SKIP(c) timer2_wait_skip(c)
#define ACK_SKIP(c) timer2_ack_skip(c)
#define VSYNC_SKIP(c) vsync_wait_skip(c)
#define MODEL_RUN(kind, hdr) do { \
    if ((int32_t)c->r[22] > 0 && (MEM_R32(c->r[18]) & 0xFDFF0000u) == (hdr)) model_run(c, kind); \
} while (0)
#else
#define SIO_SKIP(c, addr, mask) ((void)0)
#define TIMER2_SKIP(c) ((void)0)
#define ACK_SKIP(c) ((void)0)
#define VSYNC_SKIP(c) ((void)0)
#define MODEL_RUN(kind, hdr) ((void)0)
#endif

#define EVCHK() do { if (UNLIKELY(c->cycles >= c->next_event)) events_run(c); } while (0)
#define FUNC_ENTER(a) do { c->cur_func = (a); if (UNLIKELY(g_trace_calls)) trace_func(c, (a)); EVCHK(); } while (0)
#define RETURN_CHECK(a) ((void)0)
