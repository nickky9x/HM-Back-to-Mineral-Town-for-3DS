/* The horse's bag (horsefree): the two bags its pictures have. It has 4 places of 9 things; a bigger one, of 8, is sold by
 * Jeff, on his table, to who has a basket (that one lies in the bag as any thing, what is in it kept; shipbin.c has the menus). */
#include "psx.h"
#include "psx_recomp.h"
#include <string.h>
#include <stdio.h>

#define HORSE 0x80075AD4u
#define GROWN 351
#define MARK 0x3258424Fu                 /* "OBX2" */
#define OLD_MARK 0x3158424Fu             /* the first kind's, of 16 places, at +96 */
#define MARK_AT (HORSE_BOX + 52u)
#define KEPT 56u
#define CARD 0x80137830u
#define CARD_AT 0x7E00u
#define PRICE 5000

int horse_bag_places(void) { return MEM_R16(HORSE_BIG) ? 8 : 4; }
void horse_fresh(void) {}
void horse_state_loaded(void) {}
void horse_box_tick(void) {}

void horse_box_ours(void) {
    if (MEM_R32(MARK_AT) == MARK) return;
    for (uint32_t i = 0; i < KEPT; i += 4) MEM_W32(HORSE_BOX + i, 0);
    MEM_W32(MARK_AT, MARK);
}
void horse_card_save(void) {
    horse_box_ours();
    for (uint32_t i = 0; i < KEPT; i += 4) MEM_W32(CARD + CARD_AT + i, MEM_R32(HORSE_BOX + i));
    MEM_W32(CARD + CARD_AT + 96, 0);
}
void horse_card_load(void) {
    MEM_W32(MARK_AT, 0);
    horse_box_ours();
    if (MEM_R32(CARD + CARD_AT + 52) == MARK) { for (uint32_t i = 0; i < KEPT; i += 4) MEM_W32(HORSE_BOX + i, MEM_R32(CARD + CARD_AT + i)); return; }
    if (MEM_R32(CARD + CARD_AT + 96) != OLD_MARK) return;
    for (uint32_t i = 0; i < 16; i++) {         /* the two baskets of before: what does not fit is in the cabinet */
        uint32_t e = CARD + CARD_AT + i * 6;
        if (MEM_R16(e)) horse_bag_take((int16_t)MEM_R16(e), MEM_R16(e + 2), MEM_R16(e + 4) ? MEM_R16(e + 4) : 1);
    }
}

/* ------------------------------------------------------------------ the bigger one, on Jeff's table */
/* His table has a list of 13 things (24 bytes each: +2 the item, +4 flags, 1 seen), and each place a routine of its own for
 * the press of the button, that runs 8011C298 (the question, the money). In the place of his basket, once one is the
 * farmer's (the game's own then only says so), for who has a grown horse. */
#define SHELF (0x8006C838u + 0x8000u + 23988u)
#define SHELF_PLACE 5u
#define OWNED_BITS 0x80070D30u
#define HAS_BASKET 0x800u
#define ITEMS_TABLE 0x8006C858u
#define BUY 0x8011C298u
#define SHOP_STATE 0x8012D524u
#define TEXT_NO 0x8005E5A8u
#define ASKS 213u
#define THE_BAG ((int)NEW_ITEM + ITEM_HORSE_BAG)
static uint32_t place(void) {
    uint32_t list = MEM_R32(SHELF), at = list + SHELF_PLACE * 24;
    if (list < 0x80010000u || list > 0x801FFE00u || (MEM_R16(at + 2) != 100 && MEM_R16(at + 2) != THE_BAG)) return 0;
    return at;
}
static int picture_there;
static int for_sale(void) {
    horse_box_ours();
    return g_cfg.horsefree && (MEM_R32(OWNED_BITS) & HAS_BASKET) && MEM_R16(HORSE) == GROWN && !MEM_R16(HORSE_BIG);
}
/* entry of 800F5210 (the shop's things, seen or not), when an area begins (from 800F4114), before their pictures are loaded */
void horse_shelf(CPU *c) {
    picture_there = 0;
    uint32_t at = place();
    if (!at || g_view2_run || c->r[31] != 0x800F412Cu) return;
    if (!for_sale()) { MEM_W16(at + 2, 100); return; }
    MEM_W16(at + 2, (uint16_t)THE_BAG);
    MEM_W16(at + 4, (uint16_t)(MEM_R16(at + 4) | 1u));
}
/* which routine a thing on a table has (80118C28): the basket's. Its picture (800F5BC0 draws each with a record of the area's,
 * by the item): ours is made here, where the sprinklers' are on the farm */
uint32_t horse_shelf_as(uint32_t item) { return (item & 0xFFFFu) == (uint32_t)THE_BAG ? 100u : item; }
#define PICTURE_REC 0x8001CD00u
#define PICTURE_DATA 0x8001CD90u
static int drawing;
uint32_t horse_shelf_drawn(uint32_t item) { drawing = item == (uint32_t)THE_BAG; return drawing ? 100u : item; }
uint32_t horse_shelf_picture(uint32_t rec) {
    static unsigned frames;
    if (!drawing) return rec;
    drawing = 0;
    if (!picture_there || !(++frames & 127)) {
        static uint8_t dots[512];
        uint16_t pal[16];
        picture_there = item_dots(THE_BAG, dots, pal) && own_picture(PICTURE_REC, PICTURE_DATA, dots, 30, pal, 960, 0, 32);
    }
    return picture_there ? PICTURE_REC : rec;
}
/* entry of 80119470, the basket's place pressed (each frame until v0 is 1). 1: done here */
int horse_shelf_press(CPU *c) {
    uint32_t at = place();
    if (!at || g_view2_run || MEM_R16(at + 2) != THE_BAG) return 0;
    uint32_t ra = c->r[31];
    if (!for_sale() && !MEM_R32(SHOP_STATE)) { c->r[2] = 1; return 1; }
    MEM_W16(MEM_R32(ITEMS_TABLE) + (uint32_t)THE_BAG * 40u + 16u, PRICE);
    c->r[4] = (uint32_t)THE_BAG;
    c->r[5] = 2;
    c->r[6] = ASKS;
    c->r[7] = 2;                            /* (sold as the basket is: back on the table, and state 10) */
    c->r[29] -= 0x20;
    call_addr(c, BUY);
    c->r[29] += 0x20;
    c->r[31] = ra;
    return 1;
}
/* entry of 8011C298, its state 10 puts the basket by the bin: for ours, the bag is the horse's */
void horse_bag_bought(CPU *c) {
    uint32_t at = place();
    if ((c->r[4] & 0xFFFFu) != (uint32_t)THE_BAG || MEM_R32(SHOP_STATE) != 10 || g_view2_run) return;
    MEM_W32(SHOP_STATE, 9);
    MEM_W16(HORSE_BIG, 1);
    if (at) MEM_W16(at + 4, (uint16_t)(MEM_R16(at + 4) & ~1u));
    mine_says("Your horse's bag has 8 places now.");
}
void horse_text_loaded(void) {
    uint32_t at = place();
    if (g_view2_run || MEM_R32(TEXT_NO) != ASKS || !at || MEM_R16(at + 2) != THE_BAG) return;
    text_put_own("A big bag for your horse: it\ncarries twice as much.\nIt costs 5000G. Want it?");
}
