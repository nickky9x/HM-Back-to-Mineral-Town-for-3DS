/* The shipping bin that opens (shipopen): X with empty hands in front of a shipping bin opens the
 * cabinet's menu with what went in the bin today (24 places); what is taken out is not sold, what
 * is put in is shipped.
 *
 * The game keeps no list of what is in the bin: shipping an item (800F3BCC, a0 the item) adds its
 * price (800D603C) to the bin's gold (800711F8, paid and zeroed at 17:00 by 800F3D88) and one to
 * the count of its kind (800F3C9C: 25 halfwords from 800711C4, up to 999; items 161-163 also count
 * at 80070D14, 200 of them is event 95). The basket (800F3E44 puts an item in: up to 30, its
 * count at 800712C0, its kinds from +2, its gold at +52) goes into the bin whole (800F3EF0). Both
 * are undone exactly: the price comes from the item alone.
 *
 * So the save does not change: the list of what went in is kept here, in RAM nothing uses (past
 * the wide greenhouse's rows; machine.c keeps it the same in both machines), with the bin's gold
 * as it was after the last thing the list saw. A bin's gold that is not that one (paid at 17:00, a
 * diary or a save state loaded, the option turned on later) empties the list first: what is in
 * the bin then is still sold, but not shown. The same for the basket's own list against its count.
 *
 * The menu is the cabinet's (state 4 at 80126E40, as the trade between the farmers opens it, p2.c):
 * the cabinet's 64 places are put aside and the list put in its first 24; the moves (800F7D34)
 * stop at those 24 and let into them only what a bin takes (+18 of the item's 40 bytes at
 * 8006C858 nonzero), the storage asked for an item (800D57A4) is the cabinet. When the menu closes
 * (the farm's tick's end) the places are compared with the list: one taken out gives the gold and
 * the counts back, one put in is shipped by the game's own routine; the cabinet comes back. */
#include "psx.h"
#include "psx_recomp.h"
#include <string.h>

#define SHIP 0x800F3BCCu
#define ITEM_VALUE 0x800D603Cu
#define ITEM_KIND 0x800F3C9Cu
#define SHIP_KINDS 0x800711C4u      /* 25 halfwords: how many of each kind were ever shipped */
#define SHIP_GOLD 0x800711F8u
#define FISH_COUNT 0x80070D14u      /* items 161-163 shipped */
#define BASKET 0x800712C0u          /* halfword: how many in the basket */
#define BASKET_GOLD (BASKET + 52u)
#define BASKET_MOST 30

#define CABINET 0x80071042u
#define CABINET_PLACES 64
#define ITEMS_TABLE 0x8006C858u
#define MENU_FLAGS 0x8006C844u
#define MENU_OPEN 0x08000000u
#define MENU_STATE 0x80126E40u
#define MENU_RESET 0x800F6680u
#define MENU_SOUND 0x8001FABCu
#define MENU_TEXT 0x8002261Cu
#define MENU_PLACE 0x800F82FCu
#define ITEMS_TEXT 890
#define TEXT_NO 0x8005E5A8u         /* the loaded text's number (gp+820) */
#define HAND 0x8Au                  /* the player's struct: the item in the hands */
#define PLAYER_FLAGS 0x6Cu
#define BUSY (0x50u | 0x40u | 0x00800000u)  /* in an action, throwing, led */

/* the RAM kept: the part both machines share, then the menu's own */
#define BIN 0x8009C828u
#define B_GOLD (BIN + 0)            /* word: the bin's gold when the list was last right */
#define B_BASKET_N (BIN + 4)        /* halfword: the basket's items known (0xFFFF: not known) */
#define B_LIST (BIN + 8)            /* 24 places of 6 bytes (the item, 0, how many) */
#define BIN_PLACES 24
#define B_BASKET (B_LIST + BIN_PLACES * 6)   /* 30 halfwords */
#define B_SHARED_END (B_BASKET + BASKET_MOST * 2)
#define B_OPEN (B_SHARED_END)       /* halfword: the bin's menu is up */
#define B_STASH (B_SHARED_END + 4)  /* the cabinet while it is */
#define B_END (B_STASH + CABINET_PLACES * 6)
#define B_TITLE B_END              /* the menu's title, the bin's name in the game's glyphs */
#define B_TITLE_N 24u
#define STACK_MOST 99
#define BIN_LOOK 6                  /* the X looks up to three times as far for a bin (halves of its step) */
#define BIN_HIGH 300                /* from above the bin's top */
#define BIN_SIDE 100                /* ... and up to twice this to each side */

/* The basket as a box (bagstack): 8 places of 9 things, whatever goes in the rucksack; it is carried in the hands, where X opens it (3ds/ui.c).
 * They are kept where its count and its kinds were (56 bytes the game saves): how many things (+0), the places
 * (+2, 6 bytes each) and BOX_MARK (+50, the count of a kind before, at most 30). Its menu is the cabinet's, as the
 * bin's (B_OPEN 2). Thrown in, a thing goes to its place; at the bin what can be shipped is. */
#define BOX_PLACES 8
#define BOX_AT (BASKET + 2u)
#define BOX_MARK 0x4242u
#define BOX_MOST 9
#define BASKET_ITEM 100
#define PLAYER 0x80071A00u
#define BOX_NOT_NOW (0x20801870u | 0x4000014Au)
#define BASKET_IN_BIN 0x800F3EF0u
/* the menus: 1 the bin's, 2 the basket's, 3 the horse's bag (and, the basket in it, a second page for that one's), 4 the
 * bin with the horse's bag where the rucksack is */
#define B_PAGES (B_SHARED_END + 2)  /* 3's: 2 with the basket's page */
#define ASIDE 0x8001D1C0u           /* 4's: what he holds and his rucksack, 9 places, and its level */
#define BAG (PLAYER + 0xC0u)
#define BAG_LEVEL (PLAYER + 30u)
static int menu_places(void) { return MEM_R16(B_OPEN) == 5 ? 2 : MEM_R16(B_OPEN) == 3 ? (int)HORSE_PLACES * MEM_R16(B_PAGES) : MEM_R16(B_OPEN) == 2 ? BOX_PLACES : BIN_PLACES; }
static int most(void) { return g_cfg.bagstack ? BOX_MOST : 1; }
static volatile int box_asked;
static int passing;                 /* an old basket's things, on their way to the bin: the game's own */

static int closing;                 /* the menu's own shipping: not one more for the list */

static uint32_t call(CPU *c, uint32_t at, uint32_t a0, uint32_t a1) {
    uint32_t regs[32], hi = c->hi, lo = c->lo;
    memcpy(regs, c->r, sizeof regs);
    c->r[29] = regs[29] - 0x80u;
    c->r[4] = a0;
    c->r[5] = a1;
    call_addr(c, at);
    uint32_t v = c->r[2];
    memcpy(c->r, regs, sizeof regs);
    c->hi = hi;
    c->lo = lo;
    return v;
}

static uint32_t item_info(int16_t item) { return MEM_R32(ITEMS_TABLE) + (uint32_t)item * 40u; }
static int shippable(int16_t item) { return item > 0 && item != 100 && MEM_R16(item_info(item) + 18u) != 0; }
static int piles(int16_t item) { return (int8_t)MEM_R8(item_info(item) + 2u) != 1; }

static void list_clear(void) {
    for (uint32_t i = 0; i < BIN_PLACES * 6; i += 2) MEM_W16(B_LIST + i, 0);
}

/* the cabinet's menu over other places (as 800F6778 opens the cabinet and the X action marks the menu open: p2.c,
 * trade_open) */
static void menu_open(CPU *c, int what, uint32_t list, int places) {
    for (uint32_t i = 0; i < CABINET_PLACES * 6; i += 2) {
        MEM_W16(B_STASH + i, MEM_R16(CABINET + i));
        MEM_W16(CABINET + i, i < (uint32_t)places * 6 ? MEM_R16(list + i) : 0);
    }
    MEM_W16(B_OPEN, (uint16_t)what);
    p2_menu_vram_keep();
    call(c, MENU_RESET, 0, 0);
    MEM_W32(MENU_FLAGS, MEM_R32(MENU_FLAGS) | 0x00020000u);
    call(c, MENU_SOUND, 3, 0);
    MEM_W32(MENU_STATE, 4);
    call(c, 0x800226D8u, 0, 0);
    call(c, 0x80017B18u, 0, 0);
    call(c, MENU_TEXT, 3, ITEMS_TEXT);
    MEM_W32(MENU_FLAGS, MEM_R32(MENU_FLAGS) | 0x18000000u);
}
static void shed_closed(void);
static void menu_closed(void) {
    for (uint32_t i = 0; i < CABINET_PLACES * 6; i += 2) MEM_W16(CABINET + i, MEM_R16(B_STASH + i));
    MEM_W16(B_OPEN, 0);
    p2_menu_vram_back();
}

/* ------------------------------------------------------------------ the basket */
int basket_box(void) { return g_cfg.bagstack && MEM_R16(BASKET + 50u) == BOX_MARK; }
int basket_menu(void) { return MEM_R16(B_OPEN) == 2 || MEM_R16(B_OPEN) == 3; }      /* (3 the horse's two, horsebox.c) */
void basket_ask(void) { box_asked = 1; }
int basket_places(void) { return menu_places(); }
static int basket_in_bag(void) {
    for (uint32_t i = 0; i < HORSE_PLACES; i++) if (MEM_R16(HORSE_BOX + i * 6) == BASKET_ITEM) return 1;
    return 0;
}
int basket_carried(void) {
    if (MEM_R16(PLAYER + HAND) == BASKET_ITEM) return 1;
    for (uint32_t i = 0; i < 8; i++) if (MEM_R16(PLAYER + 0xC0u + i * 6) == BASKET_ITEM || basket_in_bag()) return 1;
    return 0;
}
static int bag_thing(int16_t item) {
    return item > 0 && item != BASKET_ITEM && (item < 350 || item_is_new(item)) && MEM_R32(item_info(item) + 24u) >> 31;
}
static void box_count(void) {
    int n = 0;
    for (uint32_t i = 0; i < BOX_PLACES; i++) if (MEM_R16(BOX_AT + i * 6)) n += MEM_R16(BOX_AT + i * 6 + 4) ? MEM_R16(BOX_AT + i * 6 + 4) : 1;
    MEM_W16(BASKET, (uint16_t)n);
}
/* a basket from before: what is in it is only its price: shipped */
static void box_begin(CPU *c) {
    if (basket_box()) return;
    if (MEM_R16(BASKET)) { passing = 1; call(c, BASKET_IN_BIN, 0, 0); passing = 0; }
    for (uint32_t i = 0; i < 56; i += 2) MEM_W16(BASKET + i, 0);
    MEM_W16(BASKET + 50u, BOX_MARK);
}
/* n of a thing to its places: how many did not fit */
static int put_in(uint32_t box, uint32_t places, int16_t item, uint16_t more, int n) {
    for (int pass = piles(item) ? 0 : 1; pass < 2; pass++)
        for (uint32_t i = 0; i < places && n > 0; i++) {
            uint32_t e = box + i * 6;
            if (pass ? MEM_R16(e) != 0 : (int16_t)MEM_R16(e) != item) continue;
            int had = pass ? 0 : MEM_R16(e + 4) ? MEM_R16(e + 4) : 1, k = (piles(item) ? most() : 1) - had;
            if (k > n) k = n;
            if (k <= 0) continue;
            if (pass) { MEM_W16(e, (uint16_t)item); MEM_W16(e + 2, more); }
            MEM_W16(e + 4, (uint16_t)(had + k));
            n -= k;
        }
    return n;
}

static int box_put(int16_t item, uint16_t more, int n) { return put_in(BOX_AT, BOX_PLACES, item, more, n); }

/* each frame of a thing thrown (800CC7CC, a0: +2 the item, +12 its fall, +20 / +28 its speed, +36 / +40 / +44 where): what comes
 * down near the basket on the ground goes on down in it (the game takes only what lands within 200 of its middle) */
#define BASKET_LIES 0x8007A60Cu     /* -> its record: the area's kind, +8 / +12 / +16 where */
#define BASKET_REACH 420
void basket_reach(CPU *c) {
    uint32_t s = c->r[4], b = MEM_R32(BASKET_LIES);
    int16_t id = (int16_t)MEM_R16(s + 2u);
    if (!g_cfg.bagstack || g_view2_run || id <= 0 || id == 101 || id == 390 || (int32_t)MEM_R32(s + 12u) <= 0 || b >> 21 != 0x80000000u >> 21) return;
    if ((int16_t)MEM_R16(b) != (int16_t)MEM_R16(0x800A0466u) || !MEM_R16(item_info(id) + 18u)) return;
    int32_t dx = (int32_t)(MEM_R32(s + 36u) - MEM_R32(b + 8u)), dz = (int32_t)(MEM_R32(s + 44u) - MEM_R32(b + 16u)), up = (int32_t)(MEM_R32(b + 12u) - MEM_R32(s + 40u));
    if (dx < -BASKET_REACH || dx > BASKET_REACH || dz < -BASKET_REACH || dz > BASKET_REACH || up < -40 || up > 400) return;
    MEM_W32(s + 36u, MEM_R32(b + 8u));
    MEM_W32(s + 44u, MEM_R32(b + 16u));
    MEM_W32(s + 20u, 0);
    MEM_W32(s + 28u, 0);
}
/* entry of 800F3E44 (a0 a thing thrown or put in the basket; v0 0, 1 it is full) */
int basket_throw_in(CPU *c) {
    if (!g_cfg.bagstack || g_view2_run) return 0;
    int16_t item = (int16_t)c->r[4];
    box_begin(c);
    c->r[2] = box_put(item, 0, 1) ? 1u : 0u;
    box_count();
    return 1;
}

/* entry of 800F3EF0: the basket at the bin (v0 1: something was shipped) */
int basket_ship(CPU *c) {
    if (!g_cfg.bagstack || g_view2_run || passing) return 0;
    int some = 0;
    box_begin(c);
    for (uint32_t i = 0; i < BOX_PLACES; i++) {
        uint32_t e = BOX_AT + i * 6;
        int16_t item = (int16_t)MEM_R16(e);
        if (!item || !shippable(item)) continue;
        for (int n = MEM_R16(e + 4) ? MEM_R16(e + 4) : 1; n > 0; n--) call(c, SHIP, (uint16_t)item, 0);
        for (uint32_t j = 0; j < 6; j += 2) MEM_W16(e + j, 0);
        some = 1;
    }
    box_count();
    c->r[2] = (uint32_t)some;
    return 1;
}

/* each tick: its menu when asked for and closed */
static void bag_open(CPU *c);
static void bag_and_bin(CPU *c);
static int horse_at_bin(CPU *c);
#define PRESSED 0x801231F8u
#define ON_HORSE 0x100u
static void basket_tick(CPU *c) {
    if (g_view2_run) return;
    if (MEM_R16(PLAYER + HAND) == BASKET_ITEM && !MEM_R16(HAD_BASKET)) { horse_box_ours(); MEM_W16(HAD_BASKET, 1); }
    /* on the horse the game has nothing for the button of the rucksack (R2, the console's ZR) */
    if (horse_ridden() && MEM_R32(PRESSED) & 2u && !MEM_R16(B_OPEN) && !(MEM_R32(MENU_FLAGS) & 0x18000000u) && !MEM_R32(0x800A0490u) && !(MEM_R32(PLAYER + PLAYER_FLAGS) & BOX_NOT_NOW & ~ON_HORSE)) {
        if (horse_at_bin(c)) bag_and_bin(c); else bag_open(c);
        return;
    }
    if (MEM_R16(B_OPEN) == 5) { if (!(MEM_R32(MENU_FLAGS) & MENU_OPEN)) shed_closed(); return; }
    if (MEM_R16(B_OPEN) == 3) {
        if (MEM_R32(MENU_FLAGS) & MENU_OPEN) return;
        int pages = MEM_R16(B_PAGES), left = 0;
        uint32_t mine = (uint32_t)horse_bag_places();
        for (uint32_t i = 0; i < HORSE_PLACES * 6; i += 2) MEM_W16(HORSE_BOX + i, 0);
        if (pages == 2) for (uint32_t i = 0; i < BOX_PLACES * 6; i += 2) MEM_W16(BOX_AT + i, 0);
        for (uint32_t k = 0; k < CABINET_PLACES; k++) if (MEM_R16(CABINET + k * 6) == BASKET_ITEM) { put_in(HORSE_BOX, mine, BASKET_ITEM, 0, 1); MEM_W16(CABINET + k * 6, 0); }
        for (uint32_t k = 0; k < CABINET_PLACES; k++) {     /* each where it was while there is room (they may have been tidied) */
            uint32_t e = CABINET + k * 6;
            if (!MEM_R16(e)) continue;
            int16_t item = (int16_t)MEM_R16(e);
            int n = MEM_R16(e + 4) ? MEM_R16(e + 4) : 1, second = pages == 2 && k >= HORSE_PLACES;
            for (int w = 0; w < 2 && n; w++) n = second ^ w ? (pages == 2 ? box_put(item, MEM_R16(e + 2), n) : n) : put_in(HORSE_BOX, mine, item, MEM_R16(e + 2), n);
            left += n;
        }
        if (left) LOGE("horse bag: %d things without a place", left);
        if (pages == 2) box_count();
        menu_closed();
        return;
    }
    if (!g_cfg.bagstack) return;
    if (basket_menu()) {
        if (MEM_R32(MENU_FLAGS) & MENU_OPEN) return;
        for (uint32_t i = 0; i < BOX_PLACES * 6; i += 2) MEM_W16(BOX_AT + i, 0);
        for (uint32_t i = 0; i < CABINET_PLACES; i++) {     /* (tidied, a pile may have more than 9) */
            uint32_t e = CABINET + i * 6;
            if (MEM_R16(e)) box_put((int16_t)MEM_R16(e), MEM_R16(e + 2), MEM_R16(e + 4) ? MEM_R16(e + 4) : 1);
        }
        box_count();
        menu_closed();
        return;
    }
    if (!box_asked) return;
    box_asked = 0;
    if (MEM_R16(PLAYER + HAND) != BASKET_ITEM || MEM_R16(B_OPEN) || (MEM_R32(PLAYER + PLAYER_FLAGS) & BOX_NOT_NOW) || (MEM_R32(MENU_FLAGS) & 0x18000000u)) return;
    box_begin(c);
    menu_open(c, 2, BOX_AT, BOX_PLACES);
}

/* ------------------------------------------------------------------ the horse's bag */
static void list_check(void);
static int menu_up(void) { return MEM_R16(B_OPEN) || (MEM_R32(MENU_FLAGS) & 0x18000000u); }
static void bag_open(CPU *c) {
    int two = g_cfg.bagstack && basket_in_bag();
    horse_box_ours();
    if (two) box_begin(c);
    MEM_W16(B_PAGES, two ? 2 : 1);
    menu_open(c, 3, HORSE_BOX, HORSE_PLACES);
    if (two) for (uint32_t i = 0; i < BOX_PLACES * 6; i += 2) MEM_W16(CABINET + HORSE_PLACES * 6 + i, MEM_R16(BOX_AT + i));
}
/* the pictures of what the rucksack's places have are there for these things alone */
static void bag_pictures(int in) {
    for (uint32_t i = 0; i < 8; i++) if (MEM_R16(BAG + i * 6)) between_call(&g_cpu, in ? 0x800D6A94u : 0x800D666Cu, MEM_R16(BAG + i * 6), 0);
}
/* the bin, with the horse's bag in the rucksack's place */
static void bag_and_bin(CPU *c) {
    horse_box_ours();
    for (uint32_t i = 0; i < 54; i += 2) MEM_W16(ASIDE + i, MEM_R16(i < 6 ? PLAYER + HAND + i : BAG + i - 6));
    MEM_W16(ASIDE + 54, MEM_R16(BAG_LEVEL));
    bag_pictures(0);
    for (uint32_t i = 0; i < 6; i += 2) MEM_W16(PLAYER + HAND + i, 0);
    for (uint32_t i = 0; i < 48; i += 2) MEM_W16(BAG + i, MEM_R16(HORSE_BOX + i));
    bag_pictures(1);
    MEM_W16(BAG_LEVEL, MEM_R16(HORSE_BIG) ? 2 : 1);
    list_check();
    menu_open(c, 4, B_LIST, BIN_PLACES);
}
static void bag_from_bin(void) {
    for (uint32_t i = 0; i < 48; i += 2) MEM_W16(HORSE_BOX + i, MEM_R16(BAG + i));
    bag_pictures(0);
    for (uint32_t i = 0; i < 54; i += 2) MEM_W16(i < 6 ? PLAYER + HAND + i : BAG + i - 6, MEM_R16(ASIDE + i));
    MEM_W16(BAG_LEVEL, MEM_R16(ASIDE + 54));
    bag_pictures(1);
}
#define HORSE 0x80075AD4u
#define BIN_NEAR 600
static int horse_at_bin(CPU *c) {
    int32_t x = (int32_t)MEM_R32(HORSE + 56), y = (int32_t)MEM_R32(HORSE + 60), z = (int32_t)MEM_R32(HORSE + 64);
    if (!g_cfg.shipopen) return 0;
    for (int32_t dx = -BIN_NEAR; dx <= BIN_NEAR; dx += 150)
        for (int32_t dz = -BIN_NEAR; dz <= BIN_NEAR; dz += 150)
            if (ship_bin_at(c, x + dx, y - 300, z + dz)) return 1;
    return 0;
}
/* entry of 800C8E98, the button (R2, the console's ZR) that takes a thing out of the rucksack or puts it in (a0 the player): with the
 * basket in his hands that one opens, on the horse its bag, or by a bin the bag and the bin; his hands free, on foot, by the
 * horse and looking its way, its bag. 1: done here */
int bag_button(CPU *c) {
    uint32_t hand = MEM_R16(c->r[4] + HAND);
    if (g_view2_run || c->r[4] != PLAYER || menu_up()) return 0;
    if (horse_ridden()) return 1;                   /* (basket_tick) */
    if (MEM_R32(PLAYER + PLAYER_FLAGS) & BOX_NOT_NOW) return 0;
    if (g_cfg.bagstack && hand == BASKET_ITEM) { box_begin(c); menu_open(c, 2, BOX_AT, BOX_PLACES); return 1; }
    if (!hand && horse_by()) { bag_open(c); return 1; }
    return 0;
}
#define IN_BAG "The basket is in the horse's bag."
/* entry of 800C7AC0, the button to do something (a0 the player): the basket in his hands goes into the bag of the horse before him */
int horse_takes_basket(CPU *c) {
    if (g_view2_run || c->r[4] != PLAYER || MEM_R16(PLAYER + HAND) != BASKET_ITEM || !g_cfg.bagstack || menu_up() || (MEM_R32(PLAYER + PLAYER_FLAGS) & BOX_NOT_NOW) || !horse_by()) return 0;
    horse_box_ours();
    if (put_in(HORSE_BOX, (uint32_t)horse_bag_places(), BASKET_ITEM, 0, 1)) { mine_says("The horse's bag is full."); return 1; }
    box_begin(c);
    MEM_W32(PLAYER + PLAYER_FLAGS, MEM_R32(PLAYER + PLAYER_FLAGS) & 0xE7FF7FFFu);      /* (as 800E8358 takes what is held) */
    call(c, 0x800D666Cu, BASKET_ITEM, 0);
    call(c, 0x800D7328u, PLAYER + HAND, 0);
    call(c, 0x800CB4E0u, 0, 0);
    call(c, MENU_SOUND, 7, 0);
    mine_says(IN_BAG);
    return 1;
}
/* so many of a thing for the bag; what does not fit goes to the cabinet, or is sold */
void horse_bag_take(int16_t item, uint16_t more, int n) {
    n = put_in(HORSE_BOX, (uint32_t)horse_bag_places(), item, more, n);
    for (uint32_t i = 0; i < CABINET_PLACES && n > 0; i++) {
        uint32_t e = CABINET + i * 6;
        if (MEM_R16(e)) continue;
        MEM_W16(e, (uint16_t)item); MEM_W16(e + 2, more); MEM_W16(e + 4, (uint16_t)n);
        n = 0;
    }
}

/* entry of 800F3BCC from the thing that hit the horse (800CBE2C, back at 800CBED4): into its bag; full, it is
 * shipped as on the disc */
int horse_box_throw(CPU *c) {
    int16_t item = (int16_t)c->r[4];
    if (!g_cfg.horsefree || g_view2_run || c->r[31] != 0x800CBED4u || !bag_thing(item)) return 0;
    if (horse_box_take(item)) return 1;
    mine_says("The horse's bag is full: it is sold.");
    return 0;
}
/* one of it into the horse's bag: 0 there is no place for it */
int horse_box_take(int item) {
    if (!bag_thing((int16_t)item)) return 0;
    horse_box_ours();
    if (put_in(HORSE_BOX, (uint32_t)horse_bag_places(), (int16_t)item, 0, 1)) return 0;
    if (item == BASKET_ITEM) mine_says(IN_BAG);
    return 1;
}

/* the wood shed (shed.c): 5, a place of lumber and one of stone */
#define LUMBER 0x80070D38u
#define SHED_THING(k) ((k) ? (int)NEW_ITEM + ITEM_STONE_POST : 63)
int shed_menu(void) { return MEM_R16(B_OPEN) == 5; }
void shed_menu_open(CPU *c) {
    if (menu_up()) return;
    for (int k = 0; k < 2; k++) {
        int n = MEM_R16(k ? KEPT_STONE : LUMBER);
        MEM_W16(ASIDE + (uint32_t)k * 6, (uint16_t)(n ? SHED_THING(k) : 0));
        MEM_W16(ASIDE + (uint32_t)k * 6 + 2, 0);
        MEM_W16(ASIDE + (uint32_t)k * 6 + 4, (uint16_t)n);
    }
    menu_open(c, 5, ASIDE, 2);
}
/* entry of 800F7094 (a0 the drawing's entry, a1 / a2 where, a3 how many): the game's has two digits; the shed's piles
 * take three, in the place of its cross */
int shed_number(CPU *c) {
    int n = (int)c->r[7], x = (int16_t)c->r[5], y = (int16_t)c->r[6] + 22;
    uint32_t to = c->r[4], art = 0x800A0728u, regs[32], hi = c->hi, lo = c->lo;
    if (!shed_menu() || n < 100) return 0;
    memcpy(regs, c->r, sizeof regs);
    call(c, 0x80015840u, art, 10);
    for (int k = 0; k < 3; k++) {
        call(c, 0x8001585Cu, art, (uint32_t)(k == 0 ? n / 100 % 10 : k == 1 ? n / 10 % 10 : n % 10));
        c->r[29] = regs[29] - 0x80u;
        MEM_W32(c->r[29] + 16, (uint32_t)(x + 2 + k * 10));
        MEM_W32(c->r[29] + 20, (uint32_t)y);
        c->r[4] = to; c->r[5] = art; c->r[6] = MEM_R8(art + 4); c->r[7] = MEM_R8(art + 5);
        call_addr(c, 0x80015EE8u);
        memcpy(c->r, regs, sizeof regs);
    }
    c->hi = hi;
    c->lo = lo;
    return 1;
}
static void shed_closed(void) {
    for (int k = 0; k < 2; k++) {
        int n = 0;
        for (uint32_t i = 0; i < CABINET_PLACES; i++) if (MEM_R16(CABINET + i * 6) == SHED_THING(k)) n += MEM_R16(CABINET + i * 6 + 4) ? MEM_R16(CABINET + i * 6 + 4) : 1;
        MEM_W16(k ? KEPT_STONE : LUMBER, (uint16_t)(n > 999 ? 999 : n));
    }
    menu_closed();
}

/* the list is the bin's only while the bin's gold is the one it saw */
static void list_check(void) {
    if (MEM_R32(SHIP_GOLD) == MEM_R32(B_GOLD)) return;
    list_clear();
    MEM_W32(B_GOLD, MEM_R32(SHIP_GOLD));
}

static void list_add(int16_t item, int n) {
    while (n > 0) {
        uint32_t e = 0;
        for (int i = 0; i < BIN_PLACES && !e && piles(item); i++) {
            uint32_t p = B_LIST + (uint32_t)i * 6;
            if ((int16_t)MEM_R16(p) == item && MEM_R16(p + 4) < STACK_MOST) e = p;
        }
        for (int i = 0; i < BIN_PLACES && !e; i++) {
            uint32_t p = B_LIST + (uint32_t)i * 6;
            if (!MEM_R16(p)) {
                e = p;
                MEM_W16(p, (uint16_t)item);
                MEM_W16(p + 2, 0);
                MEM_W16(p + 4, 0);
            }
        }
        if (!e) return;             /* the list is full: sold, not shown */
        int k = piles(item) ? STACK_MOST - MEM_R16(e + 4) : 1;
        if (k > n) k = n;
        MEM_W16(e + 4, (uint16_t)(MEM_R16(e + 4) + k));
        n -= k;
    }
}

/* 800F3C3C (in 800F3BCC: the bin's gold just stored, v0 the item's price, s0 the item) */
void ship_bin_shipped(CPU *c) {
    if (!g_cfg.shipopen || closing) return;
    uint32_t gold = MEM_R32(SHIP_GOLD);
    int right = gold - c->r[2] == MEM_R32(B_GOLD);
    if (MEM_R16(B_OPEN)) {          /* a sprite's, with the menu up: sold, not shown */
        if (right) MEM_W32(B_GOLD, gold);
        return;
    }
    if (!right) list_clear();
    list_add((int16_t)c->r[16], 1);
    MEM_W32(B_GOLD, gold);
}

/* 800F3E94 (in 800F3E44: the basket's gold just stored, s0 the item; its count not yet) */
void ship_bin_basket(CPU *c) {
    if (!g_cfg.shipopen) return;
    uint32_t have = MEM_R16(BASKET), known = MEM_R16(B_BASKET_N);
    if (!have) known = 0;
    if (known != have || known >= BASKET_MOST) {
        MEM_W16(B_BASKET_N, 0xFFFF);
        return;
    }
    MEM_W16(B_BASKET + known * 2, (uint16_t)c->r[16]);
    MEM_W16(B_BASKET_N, (uint16_t)(known + 1));
}

/* entry of 800F3EF0: the basket goes into the bin */
void ship_bin_basket_in(void) {
    if (!g_cfg.shipopen) return;
    uint32_t have = MEM_R16(BASKET);
    if (!have) return;
    if (MEM_R16(B_OPEN)) {          /* with the menu up: sold, not shown */
        if (MEM_R32(SHIP_GOLD) == MEM_R32(B_GOLD)) MEM_W32(B_GOLD, MEM_R32(SHIP_GOLD) + MEM_R32(BASKET_GOLD));
        MEM_W16(B_BASKET_N, 0);
        return;
    }
    list_check();
    if (MEM_R16(B_BASKET_N) == have)
        for (uint32_t i = 0; i < have; i++) list_add((int16_t)MEM_R16(B_BASKET + i * 2), 1);
    MEM_W32(B_GOLD, MEM_R32(SHIP_GOLD) + MEM_R32(BASKET_GOLD));
    MEM_W16(B_BASKET_N, 0);
}

/* 800C8314 (in the X action 800C7AC0: nothing to do there; s2 the player, sp+16/18/20 the point
 * looked at). 1: the bin's menu opened */
int ship_bin_open(CPU *c) {
    if (!g_cfg.shipopen || MEM_R16(B_OPEN)) return 0;
    uint32_t p = c->r[18], sp = c->r[29];
    if ((MEM_R32(MENU_FLAGS) & MENU_OPEN) || MEM_R16(p + HAND) || (MEM_R32(p + PLAYER_FLAGS) & BUSY)) return 0;
    int32_t px = (int32_t)MEM_R32(p + 0x100), pz = (int32_t)MEM_R32(p + 0x108), y = (int16_t)MEM_R16(sp + 18);
    int32_t dx = (int16_t)MEM_R16(sp + 16) - px, dz = (int16_t)MEM_R16(sp + 20) - pz;
    int32_t step = dx < 0 ? -dx : dx > 0 ? dx : dz < 0 ? -dz : dz;   /* the X's step: one way only */
    if (!step) return 0;
    static const int8_t side[5] = { 0, 1, -1, 2, -2 };
    int found = 0;
    for (int k = 2; k <= BIN_LOOK && !found; k++)  /* the X's point and on, by halves, and to the sides */
        for (int s = 0; s < 5 && !found; s++) {
            int32_t across = side[s] * BIN_SIDE;
            found = ship_bin_at(c, px + dx * k / 2 - dz * across / step, y - BIN_HIGH, pz + dz * k / 2 + dx * across / step);
        }
    if (!found) return 0;
    list_check();
    menu_open(c, 1, B_LIST, BIN_PLACES);
    return 1;
}

/* the storage menu's title (800F79A8, a3 for 800F8C1C: the cabinet's name in the game's table):
 * with the bin's menu up, the bin's name */
uint32_t shipbin_title(uint32_t a3) {
    if (!MEM_R16(B_OPEN)) return a3;
    if (MEM_R16(B_OPEN) >= 4) { text_write(B_TITLE, B_TITLE_N, shed_menu() ? "Shed" : "Shipping Bin"); return B_TITLE; }
    static const char *const name[6] = { "Shipping Bin", "Caixa de envio", "Kotak Kirim", "Shipping Bin",
                                         "Caja de envío", "しゅっかばこ" };
    text_write(B_TITLE, B_TITLE_N, MEM_R16(B_OPEN) == 3 ? "Horse Bag" : basket_menu() ? "Basket" : name[g_game_lang >= 0 && g_game_lang < 6 ? g_game_lang : 0]);
    return B_TITLE;
}

/* the other side's title (a2): with the horse's bag and the bin, the bag's name where the rucksack's is */
#define BAG_TITLE 0x8001D1F8u           /* 18 halfwords (the game's instructions, which nothing reads) */
uint32_t shipbin_bag_title(uint32_t a2) {
    if (MEM_R16(B_OPEN) != 4) return a2;
    text_write(BAG_TITLE, 18u, "Horse Bag");
    return BAG_TITLE;
}

/* a text was loaded (80022A94): with the bin's menu up, the question under it (the cabinet's, 890)
 * asks about the bin */
void shipbin_text_loaded(void) {
    if (!MEM_R16(B_OPEN) || MEM_R32(TEXT_NO) != ITEMS_TEXT) return;
    static const char *const ask[6] = { "I wonder what's in the\nshipping bin?", "O que tem na caixa de envio?",
                                        "Apa isi kotak kirim ini?", "Was ist wohl in der\nVersandkiste?",
                                        "¿Qué hay en la caja de envío?", "しゅっかばこに なにが あるかな?" };
    text_put_own(shed_menu() ? "Lumber and stone." : MEM_R16(B_OPEN) == 4 ? "From the horse's bag to the\nbin, or back." : MEM_R16(B_OPEN) == 3 ? MEM_R16(B_PAGES) == 2 ? "The next page is the basket." : "What is in the horse's bag?" : basket_menu() ? "What is in the basket?" : ask[g_game_lang >= 0 && g_game_lang < 6 ? g_game_lang : 0]);
}

/* entry of 800F7D34 (a0 / a2 the slot and page moved from, a1 / a3 to; slots 9-16 the storage's
 * page): only the bin's 24 places, and into them only what a bin takes */
/* a move of the bin's menu it does not let happen: past its 24 places, or what a bin does not take */
int ship_bin_refuses(CPU *c, int32_t fs, int32_t ts, int32_t fp, int32_t tp) {
    if (!MEM_R16(B_OPEN)) return 0;
    int32_t slot[2] = { fs, ts }, page[2] = { fp, tp };
    int kind = MEM_R16(B_OPEN);
    if (kind == 4 && (!fs || !ts)) return 1;            /* (his hands are not in it) */
    for (int k = 0; k < 2; k++)
        if (slot[k] >= 9 && (page[k] * 8 + slot[k] - 9 >= menu_places() || (kind == 3 && !page[k] && slot[k] - 9 >= horse_bag_places()))) return 1;
    for (int k = 0; k < 2; k++) {       /* what lands in the storage: from's to a place there, to's back */
        if (kind == 5 && slot[0] >= 9 && slot[1] >= 9) return 1;
        if (kind == 3) {                /* the basket: from the hands to the bag's own page and back, no other way */
            uint32_t b = call(c, MENU_PLACE, (uint32_t)slot[k], (uint32_t)page[k]);
            if (MEM_R16(b) == BASKET_ITEM) { if (slot[1 - k] >= 9 ? page[1 - k] != 0 : slot[1 - k] != 0) return 1; continue; }
        }
        if (slot[1 - k] < 9 || slot[k] >= 9) continue;
        if (kind == 5) {
            int it = (int16_t)MEM_R16(call(c, MENU_PLACE, (uint32_t)slot[k], (uint32_t)page[k]));
            if (it && it != SHED_THING(slot[1 - k] - 9)) return 1;
            continue;
        }
        uint32_t e = call(c, MENU_PLACE, (uint32_t)slot[k], (uint32_t)page[k]);
        int16_t item = (int16_t)MEM_R16(e);
        if (item && !(basket_menu() ? bag_thing(item) : shippable(item))) return 1;
    }
    return 0;
}

int ship_bin_move(CPU *c) {
    if (!ship_bin_refuses(c, (int32_t)c->r[4], (int32_t)c->r[5], (int16_t)c->r[6], (int16_t)c->r[7])) return 0;
    c->r[2] = 0;
    return 1;
}

/* entry of 800D57A4 (a0 an item: the storage it goes to, 1 the cabinet) */
int ship_bin_kind(CPU *c) {
    if (MEM_R16(B_OPEN) == 3 && c->r[4] == BASKET_ITEM) { c->r[2] = 1; return 1; }
    if (shed_menu() && (c->r[4] == 63 || (int16_t)c->r[4] == SHED_THING(1))) { c->r[2] = 1; return 1; }
    if (!MEM_R16(B_OPEN) || !(basket_menu() ? bag_thing((int16_t)c->r[4]) : shippable((int16_t)c->r[4]))) return 0;
    c->r[2] = 1;
    return 1;
}

static int count_in(uint32_t at, int places, int16_t item) {
    int n = 0;
    for (int i = 0; i < places; i++) {
        uint32_t e = at + (uint32_t)i * 6;
        if ((int16_t)MEM_R16(e) == item) n += MEM_R16(e + 4) ? MEM_R16(e + 4) : 1;
    }
    return n;
}

static void unship(CPU *c, int16_t item, int n) {
    uint32_t price = call(c, ITEM_VALUE, (uint16_t)item, 0) * (uint32_t)n, gold = MEM_R32(SHIP_GOLD);
    MEM_W32(SHIP_GOLD, gold > price ? gold - price : 0);
    int32_t kind = (int32_t)call(c, ITEM_KIND, (uint16_t)item, 0);
    if (kind >= 0) {
        uint32_t k = SHIP_KINDS + (uint32_t)kind * 2;
        MEM_W16(k, MEM_R16(k) > n ? MEM_R16(k) - n : 0);
    }
    if (item >= 161 && item <= 163) MEM_W16(FISH_COUNT, MEM_R16(FISH_COUNT) > n ? MEM_R16(FISH_COUNT) - n : 0);
}

/* the farm's tick's end (800C1874): the bin's menu closed */
void ship_bin_tick(CPU *c) {
    basket_tick(c);
    if ((MEM_R16(B_OPEN) != 1 && MEM_R16(B_OPEN) != 4) || (MEM_R32(MENU_FLAGS) & MENU_OPEN)) return;
    if (MEM_R16(B_OPEN) == 4) bag_from_bin();
    int16_t seen[BIN_PLACES * 2];
    int ns = 0;
    for (int w = 0; w < 2; w++)
        for (int i = 0; i < BIN_PLACES; i++) {
            int16_t item = (int16_t)MEM_R16((w ? CABINET : B_LIST) + (uint32_t)i * 6);
            int known = 0;
            for (int k = 0; k < ns; k++) known |= seen[k] == item;
            if (item > 0 && !known) seen[ns++] = item;
        }
    closing = 1;
    for (int k = 0; k < ns; k++) {
        int d = count_in(CABINET, BIN_PLACES, seen[k]) - count_in(B_LIST, BIN_PLACES, seen[k]);
        if (d < 0) unship(c, seen[k], -d);
        for (; d > 0; d--) call(c, SHIP, (uint16_t)seen[k], 0);
        LOGD("shipopen: item %d %+d", seen[k], count_in(CABINET, BIN_PLACES, seen[k]) - count_in(B_LIST, BIN_PLACES, seen[k]));
    }
    closing = 0;
    list_clear();
    for (int i = 0, n = 0; i < BIN_PLACES; i++) {
        uint32_t e = CABINET + (uint32_t)i * 6;
        if (!MEM_R16(e)) continue;
        for (uint32_t j = 0; j < 6; j += 2) MEM_W16(B_LIST + (uint32_t)n * 6 + j, MEM_R16(e + j));
        n++;
    }
    MEM_W32(B_GOLD, MEM_R32(SHIP_GOLD));
    for (uint32_t i = 0; i < CABINET_PLACES * 6; i += 2) MEM_W16(CABINET + i, MEM_R16(B_STASH + i));
    MEM_W16(B_OPEN, 0);
    p2_menu_vram_back();
}
