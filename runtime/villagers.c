/* Two talks of the mod's. Saibara makes the Mystrile bell (animalcare): asked with the bell equipped and nothing in the hands, for a
 * Mystrile, at the price and in the days of his Mystrile tools. Greg (bigmine): who has shipped 50 fish and had his visit but has
 * no fishing pole any more (sold, lost) gets another. (As sprinkler.c: the text the talk loads is written over.) */
#include "psx.h"
#include "psx_recomp.h"
#include <stdio.h>
#include <string.h>

#define SAIBARA 4
#define GREG 32
#define BELL 29
#define POLE 57
#define MYSTRILE 96
#define PRICE 5000
#define DAYS 3
#define FISH 0x8007621Cu                 /* how many live in the pond, what Greg's visit asks (50) */
#define GREG_CAME (251 + 177)            /* the flag of that visit, done */
#define FLAG_GET 0x8001AF44u
#define FLAG_SET 0x8001AF70u
#define TOOL_HAND 0x80071A84u
#define MONEY 0x80071A5Cu
#define DATE 0x80070CF0u
#define BAG 0x80071AC0u
#define BAG_LEVEL 0x80071A1Eu
#define CABINET 0x80071042u
#define SOUND 0x8001FABCu
#define GOOD_SOUND 19
#define DROP_PICTURE 0x800D666Cu
#define HORSE 0x80075AD4u

enum { NOTHING, ASKS, SHOWN, LATER, READY, NO_ROOM, POLE_AGAIN, POLE_NO_ROOM };
static int talk, line;
static int today(void) { return MEM_R16(DATE) * 120 + MEM_R16(DATE + 2) * 30 + MEM_R16(DATE + 4); }

static uint32_t bag_places(void) { int l = (int16_t)MEM_R16(BAG_LEVEL); return 2u << (l < 0 ? 0 : l > 2 ? 2 : l); }
static uint32_t ore_at(int *in_bag) {
    for (uint32_t i = 0; i < bag_places() + 64; i++) {
        uint32_t e = i < bag_places() ? BAG + i * 6 : CABINET + (i - bag_places()) * 6;
        if (MEM_R16(e) == MYSTRILE) { *in_bag = i < bag_places(); return e; }
    }
    return 0;
}

void people_talk_start(uint32_t villager, uint32_t player) {
    int who = MEM_R16(villager);
    talk = NOTHING;
    if (g_view2_run || MEM_R16(player + 0x8A)) return;
    if (who == SAIBARA && g_cfg.animalcare) {
        int day = MEM_R16(KEPT_BELL);
        if (day) {
            if (today() + 1 < day && !mine_free_of_rules()) { if (!MEM_R16(TOOL_HAND)) talk = LATER; return; }
            talk = mine_give_tool((int)NEW_ITEM + ITEM_MYSTRILE_BELL) ? READY : NO_ROOM;
            if (talk == READY) MEM_W16(KEPT_BELL, 0);
        } else if (MEM_R16(TOOL_HAND) == BELL && !mine_tool_there((int)NEW_ITEM + ITEM_MYSTRILE_BELL)) talk = ASKS;
    } else if (who == GREG && g_cfg.bigmine && MEM_R16(FISH) >= 50 && !mine_tool_there(POLE) && between_call(&g_cpu, FLAG_GET, GREG_CAME, 0) == 1)
        talk = mine_give_tool(POLE) ? POLE_AGAIN : POLE_NO_ROOM;
}
void people_text_loaded(void) {
    char t[160];
    if (g_view2_run) return;
    if (talk == SHOWN) talk = NOTHING;
    if (talk == NOTHING) return;
    switch (talk) {
    case ASKS: snprintf(t, sizeof t, "A Mystrile bell sends them\nin and out by itself. One\nMystrile and 5000G?| Yes, please.\n No, thank you."); break;
    case LATER: { int d = MEM_R16(KEPT_BELL) - today() - 1; snprintf(t, sizeof t, "Your bell is not ready.\nCome back in %d %s.", d, d == 1 ? "day" : "days"); break; }
    case READY: snprintf(t, sizeof t, "Your Mystrile bell is done.\nHere it is."); break;
    case NO_ROOM: snprintf(t, sizeof t, "Your Mystrile bell is done,\nbut you have no room for it."); break;
    case POLE_AGAIN: snprintf(t, sizeof t, "What, your fishing pole is\ngone? A fisher like you needs\none. Take this."); break;
    default: snprintf(t, sizeof t, "I have a fishing pole for\nyou, but you have no room\nfor it."); break;
    }
    talk_put(talk_put_words(5, t), 0xFFFF);
    if (talk == READY || talk == POLE_AGAIN) between_call(&g_cpu, SOUND, GOOD_SOUND, 0);
    talk = talk == ASKS ? SHOWN : NOTHING;
    (void)line;
}
void people_menu_answered(uint32_t answer) {
    int in_bag = 0;
    if (g_view2_run || talk != SHOWN) return;
    talk = NOTHING;
    if (answer != 1) return;
    uint32_t e = ore_at(&in_bag);
    if (!e) { mine_says("It takes 1 Mystrile: you have none."); return; }
    if ((int32_t)MEM_R32(MONEY) < PRICE) { mine_says("It costs 5000G."); return; }
    int has = MEM_R16(e + 4) ? MEM_R16(e + 4) : 1;
    if (has > 1) MEM_W16(e + 4, (uint16_t)(has - 1));
    else { for (uint32_t j = 0; j < 6; j += 2) MEM_W16(e + j, 0); if (in_bag) between_call(&g_cpu, DROP_PICTURE, MYSTRILE, 0); }
    MEM_W32(MONEY, MEM_R32(MONEY) - PRICE);
    MEM_W16(KEPT_BELL, (uint16_t)(today() + 1 + DAYS));
    between_call(&g_cpu, SOUND, GOOD_SOUND, 0);
    mine_says("The Mystrile bell is ready in 3 days. Your own stays with you.");
}

void people_debug(int what) {
    switch (what) {
    case DEBUG_BELL: if (!mine_tool_there(BELL)) mine_give_tool(BELL); if (!mine_tool_there((int)NEW_ITEM + ITEM_MYSTRILE_BELL)) mine_give_tool((int)NEW_ITEM + ITEM_MYSTRILE_BELL); mine_says("Debug: both bells are with your tools."); break;
    case DEBUG_GREG: {
        if (MEM_R16(FISH) < 50) MEM_W16(FISH, 50);
        between_call(&g_cpu, FLAG_SET, GREG_CAME, 1);
        for (uint32_t i = 0; i < 73; i++) { uint32_t e = !i ? TOOL_HAND : i < 9 ? 0x80071A90u + (i - 1) * 6 : 0x80070EC2u + (i - 9) * 6; if (MEM_R16(e) == POLE) for (uint32_t k = 0; k < 6; k += 2) MEM_W16(e + k, 0); }
        mine_says("Debug: 50 fish, no fishing pole. Talk to Greg.");
        break;
    }
    case DEBUG_HORSE:
        if (MEM_R16(HORSE) != 350 && MEM_R16(HORSE) != 351) { mine_says("Debug: you have no horse yet (Barley gives it, in Spring)."); break; }
        MEM_W16(HORSE, 351); MEM_W16(HORSE + 22, 255); mine_says("Debug: a grown horse once you leave the farm and come back."); break;
    case DEBUG_BAG: horse_box_ours(); MEM_W16(HORSE_BIG, !MEM_R16(HORSE_BIG)); mine_says(MEM_R16(HORSE_BIG) ? "Debug: the horse's bag has 8 places." : "Debug: the horse's bag has 4 places."); break;
    case DEBUG_WEATHER: { int w = (MEM_R16(0x8007AD00u) + 1) % 5; static const char *const N[5] = { "Debug: weather fine.", "Debug: weather rain.", "Debug: weather snow.", "Debug: weather hurricane.", "Debug: weather blizzard." }; MEM_W16(0x8007AD00u, (uint16_t)w); mine_says(N[w]); break; }
    case DEBUG_DAY: MEM_W16(0x80070CF8u, 5); MEM_W16(0x80070CFAu, 50); mine_says("Debug: 5:50. The day ends at 6 (you are outside)."); break;
    }
}
