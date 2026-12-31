/* The horse's bag (horsefree): the two bags its pictures have. It has 4 places of 9 things; a bigger one, of 8, is sold by
 * Jeff to who has a basket (it lies in the bag as any thing, what is in it kept; shipbin.c has the menus). */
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
#define JEFF 1
#define PRICE 5000
#define MONEY 0x80071A5Cu
#define DAY 0x80070CF4u
#define TOOL_HAND 0x80071A84u
#define SOUND 0x8001FABCu
#define GOOD_SOUND 19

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

/* ------------------------------------------------------------------ the bigger one: Jeff speaks of it, once a day */
static int shop, told;
static void say(const char *s) {
    LOGI("%s", s);
#ifdef __3DS__
    ui_said(s);
#endif
}
void horse_talk_start(uint32_t villager, uint32_t player) {
    shop = 0;
    if (!g_cfg.horsefree || g_view2_run || MEM_R16(villager) != JEFF || MEM_R16(player + 0x8A) || MEM_R16(HORSE) != GROWN) return;
    if (curse_tool((int16_t)MEM_R16(TOOL_HAND)) == 1 || (!MEM_R16(HAD_BASKET) && !basket_carried())) return;        /* (the hoe: his seeds) */
    horse_box_ours();
    if (MEM_R16(HORSE_BIG) || told == MEM_R16(DAY) + 1) return;
    told = MEM_R16(DAY) + 1;
    shop = 1;
}
void horse_text_loaded(void) {
    if (g_view2_run) return;
    if (shop == 2) shop = 0;
    if (shop != 1) return;
    shop = 2;
    talk_put(talk_put_words(5, "A big bag for your horse:\nit carries twice as much.\nFor 5000G?| Yes, please.\n No, thank you."), 0xFFFF);
}
void horse_menu_answered(uint32_t answer) {
    if (g_view2_run || shop != 2) return;
    shop = 0;
    if (answer != 1) return;
    if ((int32_t)MEM_R32(MONEY) < PRICE) { say("It costs 5000G."); return; }
    MEM_W32(MONEY, MEM_R32(MONEY) - PRICE);
    MEM_W16(HORSE_BIG, 1);
    between_call(&g_cpu, SOUND, GOOD_SOUND, 0);
    say("Your horse's bag has 8 places now.");
}
