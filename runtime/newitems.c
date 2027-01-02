/* Things the game never had (Friends of Mineral Town's: Elli Leaves, the mines' jewels, the stones and
 * gems), as items like any other.
 *
 * An item is its number, used four ways: its record (40 bytes at the word 8006C858 + number * 40, the
 * table at 8004B1A4, full up to 371), its text (the file 5 of A_FILE.BIN, 8 KB each, from +0x1800; the
 * numbers after the items' are other texts) and its picture (a sector of A_FILE.BIN each from 0x3C19000).
 * Ours are numbered from NEW_ITEM on, so that number * 40 falls in RAM nothing reads (the instructions of the
 * farm module's 80104EC8, which run from the recompiled code) and nothing else has those numbers: the game's own routines then find the records by themselves (written again each tick).
 * Text and picture are asked from the disc: the place asked for is moved (80014CBC, and where the
 * pictures' place is made) to one of the texts named "Dummy", which nothing shows, and those sectors are
 * made here (cdrom.c) from another item's: the same shapes in other colours, and our words.
 * The menus load the pictures of the numbers 0-399 in five pieces of 80 (800F77F0): a sixth is ours. */
#include "psx.h"
#include "psx_recomp.h"
#include <stdlib.h>
#include <string.h>

#define TABLE 0x8004B1A4u
#define A_FILE_LBA 0x8005E430u
#define FILE_START(n) (0x80048B1Cu + (n) * 40u + 36u)       /* where each file of A_FILE.BIN starts */
#define TEXTS 5u
#define TEXT_SIZE 0x2000u
#define TEXT_AT 0x1800u
#define PICTURES_AT 0x3C19000u
#define PICTURE_BLOCK 394u          /* six dummies in a row: 20 pictures */
#define PICTURE_BLOCK_2 990u        /* and three: 12 */
#define OLD_NEW 20
#define INGREDIENTS 0x8012CF00u     /* 8 halfwords, what is on the kitchen's table */
#define RECIPES 0x80071318u         /* the dishes known: 80 of 22 bytes */
#define NOT_EATEN 0

typedef struct {
    uint16_t like, icon;            /* the item its record is copied from, and its picture */
    int price;                      /* what it sells for */
    int8_t stamina, tired;          /* when eaten */
    uint8_t ramp[3][3];             /* its colours: dark, middle, light (red, green, blue) */
    const char *name, *text;
} New;
static const New news[NEW_ITEMS] = {
    [ITEM_ELLI_LEAVES]    = { 156, 156, 0, 100, -50, { { 232, 176, 192 }, { 248, 208, 220 }, { 255, 240, 244 } }, "Elli Leaves",
        "A herb blend from Elli.\nIt restores a lot of stamina\nand takes your fatigue away." },
    [ITEM_BLACK_GRASS]    = { 93, 93, 10, 5, -5, { { 16, 16, 24 }, { 56, 56, 72 }, { 128, 128, 152 } }, "Black Grass",
        "It grows deep in the mines.\nEating it recovers a little\nof your power." },
    [ITEM_MYTHIC_STONE]   = { 98, 62, 20000, 0, 0, { { 16, 8, 32 }, { 72, 32, 112 }, { 176, 120, 232 } }, "Mythic Stone",
        "A stone of legend.\nSaibara can forge a blessed\ntool into a Mythic one\nwith it." },
    [ITEM_TELEPORT_STONE] = { 29, 98, 0, 0, 0, { { 105, 42, 91 }, { 203, 98, 180 }, { 239, 222, 235 } }, "Teleport Stone",
        "Equip it, then choose a\nplace on the map to go\nthere." },
    [ITEM_GODDESS_GEM]    = { 29, 96, 0, 0, 0, { { 102, 110, 142 }, { 176, 179, 205 }, { 237, 235, 240 } }, "Goddess Gem",
        "Nine Goddess Jewels in one.\nIt restores your stamina\nlittle by little when equipped." },
    [ITEM_KAPPA_GEM]      = { 29, 96, 0, 0, 0, { { 28, 68, 23 }, { 59, 149, 50 }, { 194, 213, 90 } }, "Kappa Gem",
        "Nine Kappa Jewels in one.\nIt takes your fatigue away\nlittle by little when equipped." },
    [ITEM_GODDESS_JEWEL]  = { 98, 232, 0, 0, 0, { { 16, 104, 56 }, { 96, 224, 136 }, { 232, 255, 240 } }, "Goddess Jewel",
        "There are nine of these in\nthe Spring Mine.\nWhat happens when you have\nthem all?" },
    [ITEM_KAPPA_JEWEL]    = { 98, 232, 0, 0, 0, { { 8, 56, 104 }, { 32, 152, 200 }, { 208, 248, 255 } }, "Kappa Jewel",
        "There are nine of these in\nthe Lake Mine.\nWhat happens when you have\nthem all?" },
    [ITEM_PINK_DIAMOND]   = { 98, 98, 10000, 0, 0, { { 160, 40, 104 }, { 255, 136, 192 }, { 255, 240, 248 } }, "Pink Diamond",
        "A very rare jewel from the\nLake Mine.\nIt sells for a fortune." },
    [ITEM_ALEXANDRITE]    = { 98, 232, 10000, 0, 0, { { 72, 8, 72 }, { 176, 32, 136 }, { 255, 176, 224 } }, "Alexandrite",
        "A very rare jewel from the\nLake Mine.\nIt sells for a fortune." },
    [ITEM_DIAMOND]        = { 98, 98, 100, 0, 0, { { 104, 112, 136 }, { 200, 216, 232 }, { 255, 255, 255 } }, "Diamond",
        "A jewel from the Lake Mine." },
    [ITEM_EMERALD]        = { 98, 98, 80, 0, 0, { { 0, 56, 24 }, { 16, 144, 64 }, { 152, 232, 168 } }, "Emerald",
        "A jewel from the Lake Mine." },
    [ITEM_RUBY]           = { 98, 98, 75, 0, 0, { { 88, 0, 16 }, { 216, 24, 40 }, { 255, 184, 176 } }, "Ruby",
        "A jewel from the Lake Mine." },
    [ITEM_TOPAZ]          = { 98, 98, 70, 0, 0, { { 120, 72, 0 }, { 240, 184, 24 }, { 255, 248, 184 } }, "Topaz",
        "A jewel from the Lake Mine." },
    [ITEM_PERIDOT]        = { 98, 98, 68, 0, 0, { { 64, 88, 0 }, { 168, 208, 40 }, { 240, 255, 184 } }, "Peridot",
        "A jewel from the Lake Mine." },
    [ITEM_FLUORITE]       = { 97, 232, 65, 0, 0, { { 0, 80, 88 }, { 64, 200, 200 }, { 216, 255, 248 } }, "Fluorite",
        "A mineral from the\nLake Mine." },
    [ITEM_AGATE]          = { 97, 232, 62, 0, 0, { { 80, 32, 8 }, { 200, 104, 40 }, { 255, 216, 168 } }, "Agate",
        "A mineral from the\nLake Mine." },
    [ITEM_AMETHYST]       = { 97, 97, 60, 0, 0, { { 48, 16, 96 }, { 136, 72, 208 }, { 232, 208, 255 } }, "Amethyst",
        "A mineral from the\nLake Mine." },
    [ITEM_SAND_ROSE]      = { 97, 97, 60, 0, 0, { { 112, 56, 48 }, { 216, 152, 128 }, { 255, 232, 208 } }, "Sand Rose",
        "Sand and minerals that grew\ninto the shape of a rose." },
    [ITEM_MOON_STONE]     = { 123, 98, 55, 0, 0, { { 70, 79, 84 }, { 168, 171, 176 }, { 242, 242, 242 } }, "Moon Stone",
        "A stone that shines like\nthe moon." },
    [ITEM_EGG_P] = { 232, 232, 180, 10, -5, { { 120, 120, 88 }, { 212, 210, 176 }, { 255, 255, 240 } }, "Egg P",
        "Laid by a chicken that\nwon a prize and lives\noutside." },
    [ITEM_EGG_X] = { 232, 232, 350, 30, -15, { { 184, 36, 64 }, { 248, 112, 136 }, { 255, 228, 230 } }, "Egg X",
        "Laid by a chicken that\nwon a prize and lives\noutside. Very, very rare!" },
    [ITEM_MAYO_P] = { 229, 229, 450, 10, -5, { { 120, 120, 88 }, { 212, 210, 176 }, { 255, 255, 240 } }, "Mayonnaise P",
        "Made of an egg\nof the grade P." },
    [ITEM_MAYO_X] = { 229, 229, 800, 30, -15, { { 184, 36, 64 }, { 248, 112, 136 }, { 255, 228, 230 } }, "Mayonnaise X",
        "Made of an egg\nof the grade X." },
    [ITEM_MILK_P] = { 227, 227, 500, 10, -5, { { 120, 120, 88 }, { 212, 210, 176 }, { 255, 255, 240 } }, "Milk P",
        "Milk of a cow that\nwon a prize and lives\noutside." },
    [ITEM_MILK_X] = { 227, 227, 800, 30, -15, { { 184, 36, 64 }, { 248, 112, 136 }, { 255, 228, 230 } }, "Milk X",
        "Milk of a cow that\nwon a prize and lives\noutside. Very, very rare!" },
    [ITEM_CHEESE_P] = { 228, 228, 750, 10, -5, { { 120, 120, 88 }, { 212, 210, 176 }, { 255, 255, 240 } }, "Cheese P",
        "Made of milk\nof the grade P." },
    [ITEM_CHEESE_X] = { 228, 228, 1500, 30, -15, { { 184, 36, 64 }, { 248, 112, 136 }, { 255, 228, 230 } }, "Cheese X",
        "Made of milk\nof the grade X." },
    [ITEM_WOOL_P] = { 231, 231, 1000, 0, 0, { { 120, 120, 88 }, { 212, 210, 176 }, { 255, 255, 240 } }, "Wool P",
        "Wool of a sheep that\nwon a prize and lives\noutside." },
    [ITEM_WOOL_X] = { 231, 231, 2000, 0, 0, { { 184, 36, 64 }, { 248, 112, 136 }, { 255, 228, 230 } }, "Wool X",
        "Wool of a sheep that\nwon a prize and lives\noutside. Very, very rare!" },
    [ITEM_YARN_P] = { 230, 230, 1500, 0, 0, { { 120, 120, 88 }, { 212, 210, 176 }, { 255, 255, 240 } }, "Yarn ball P",
        "Made of wool\nof the grade P." },
    [ITEM_YARN_X] = { 230, 230, 4000, 0, 0, { { 184, 36, 64 }, { 248, 112, 136 }, { 255, 228, 230 } }, "Yarn ball X",
        "Made of wool\nof the grade X." },
    [ITEM_SPRINKLER_1] = { 58, 97, 0, 0, 0, { { 0 } }, "Copper Sprinkler", "Put it on the field.\nEvery morning it waters\n3 by 3 squares." },
    [ITEM_SPRINKLER_2] = { 58, 97, 0, 0, 0, { { 0 } }, "Silver Sprinkler", "Put it on the field.\nEvery morning it waters\n5 by 5 squares." },
    [ITEM_SPRINKLER_3] = { 58, 97, 0, 0, 0, { { 0 } }, "Gold Sprinkler", "Put it on the field.\nEvery morning it waters\n7 by 7 squares." },
    [ITEM_PIRATE_TREASURE] = { 98, 97, 10000, 0, 0, { { 0 } }, "Pirate Treasure", "A chest full of gold.\nIt sells for a fortune." },
    [ITEM_FISH_FOSSIL] = { 98, 97, 5000, 0, 0, { { 0 } }, "Fossil of Fish", "A fish of long ago,\nturned to stone.\nIt sells for a lot." },
    [ITEM_ADZUKI_SEEDS] = { 44, 34, 0, 0, 0, { { 64, 12, 20 }, { 152, 36, 52 }, { 236, 168, 160 } }, "Adzuki seeds", "They are sown in Autumn.\nRipe in 10 days, and every\n4 days after that." },
    [ITEM_CHILI_SEEDS] = { 44, 34, 0, 0, 0, { { 96, 0, 0 }, { 224, 32, 24 }, { 255, 184, 152 } }, "Chili pepper seeds", "They are sown in Autumn.\nRipe in 12 days, and every\n5 days after that." },
    [ITEM_SUNSWEET_SEEDS] = { 53, 53, 0, 0, 0, { { 0 } }, "Sunsweet seeds", "A flower of Autumn.\nIt blooms in 10 days." },
    [ITEM_ADZUKI] = { 79, 97, 80, 2, 0, { { 0 } }, "Adzuki beans", "Small red beans,\nthe best for sweets." },
    [ITEM_CHILI] = { 79, 97, 100, 1, 0, { { 0 } }, "Chili pepper", "A red pepper,\nvery, very hot." },
    [ITEM_SUNSWEET] = { 84, 84, 10, 0, 0, { { 0 } }, "Sunsweet flower", "An orange flower\nof Autumn." },
    [ITEM_STONE_POST] = { 63, 97, 0, 0, 0, { { 0 } }, "Stone", "Stick it into the ground: a\nfence that does not rot.\nThe wood shed keeps it." },
    [ITEM_BROKEN_POST] = { 373, 97, 0, 0, 0, { { 0 } }, "Broken stone", "A storm broke it.\nThe hammer clears it." },
    [ITEM_GIANT] = { 373, 97, 0, 0, 0, { { 0 } }, "Giant crop", "Four crops grown into one." },
    [ITEM_MYSTRILE_BELL] = { 29, 97, 0, 0, 0, { { 0 } }, "Mystrile Bell", "The animals come to you.\nRung with ZL, it sends them\nout of their house, or in." },
    [ITEM_HORSE_BAG] = { 98, 97, 0, 0, 0, { { 0 } }, "Horse bag", "It carries 8 things." },
};
/* where the texts are, in sectors from the texts' start: the dummies (the pictures have PICTURE_BLOCK), what the
 * pictures leave, two texts with nothing and 28 sectors of A_FILE.BIN with nothing, after the texts */
#define NOTHING_AT 14389u
/* That is room for DISC_ITEMS. The ones after them are asked from sectors no disc has (a CD ends before 360000), which
 * cdrom.c lets us make whole: the texts first, 4 sectors each, then the pictures */
#define DISC_ITEMS 32
#define BEYOND NEW_ITEM_BEYOND
#define BEYOND_PICTURES 512u
static uint32_t beyond(void) { return (BEYOND - MEM_R32(A_FILE_LBA)) * 2048u; }        /* as a place in A_FILE.BIN */
#define D(n) (n) * 4
static const uint16_t text_place[DISC_ITEMS] = { D(475), D(476), D(477), D(478), D(479), D(558), D(559), D(630), D(882), D(883), D(884), D(885), D(886), D(887), D(916), D(917), D(918), D(965), D(966), D(967), D(968), D(969), D(348), D(349), PICTURE_BLOCK * 4 + 20,
    NOTHING_AT + 0, NOTHING_AT + 4, NOTHING_AT + 8, NOTHING_AT + 12, NOTHING_AT + 16, NOTHING_AT + 20, NOTHING_AT + 24 };
#undef D

static int number(uint32_t id) { return id >= NEW_ITEM && id < NEW_ITEM + NEW_ITEMS ? (int)(id - NEW_ITEM) : -1; }
int item_is_new(int id) { return number((uint32_t)id) >= 0; }
const char *item_new_name(int id) { return number((uint32_t)id) < 0 ? NULL : news[number((uint32_t)id)].name; }
const char *item_new_text(int id) { return number((uint32_t)id) < 0 ? NULL : news[number((uint32_t)id)].text; }

/* testing: the empty place of the item in hand is touched on the bottom screen: the next of them appears */
#define NEW_TEST g_cfg.debugmode
#define ITEM_IN_HAND 0x80071A8Au
#define PLAYER_STATE 0x80071A6Cu
#define NOT_NOW (0x20801870u | 0x4000014Au)
#define MENU_FLAGS 0x8006C844u
#define GIVEN 0x8001C5A0u           /* after the records: an item as the game keeps them (number, 0, how many) */
static volatile int asked;
void new_item_try(void) { if (NEW_TEST) asked = 1; }
static void try_give(void) {
    static uint32_t next;
    if (!asked) return;
    asked = 0;
    if (g_view2_run || MEM_R16(ITEM_IN_HAND) || (MEM_R32(PLAYER_STATE) & NOT_NOW) || (MEM_R32(MENU_FLAGS) & 0x18000000u)) return;
    while (next % NEW_ITEMS == ITEM_BROKEN_POST || next % NEW_ITEMS == ITEM_GIANT || next % NEW_ITEMS == ITEM_HORSE_BAG) next++;
    MEM_W16(GIVEN, NEW_ITEM + next++ % NEW_ITEMS);
    MEM_W16(GIVEN + 2, 0);
    MEM_W16(GIVEN + 4, 1);
    between_call(&g_cpu, 0x800CB540u, GIVEN, 0);
}

/* ------------------------------------------------------------------ what the people think of them */
/* as the game's table: 0 loves .. 4 hates, three bits a person, ten people a word */
static const uint32_t tastes[NEW_ITEMS][4] = {
    [ITEM_ELLI_LEAVES] = { 0x00450682u, 0x102C0619u, 0x030D30DAu, 0x12494492u },
    [ITEM_BLACK_GRASS] = { 0x0865368Au, 0x0969061Bu, 0x036E24DCu, 0x12494512u },
    [ITEM_PINK_DIAMOND] = { 0x030C0012u, 0x2001811Cu, 0x0B403020u, 0x124814A2u },
    [ITEM_DIAMOND] = { 0x030C0012u, 0x2001811Cu, 0x0B203020u, 0x124814A2u },
    [ITEM_ALEXANDRITE] = { 0x138C18DAu, 0x2371291Cu, 0x0B2DB723u, 0x124814A2u },
    [ITEM_EMERALD] = { 0x0B2C125Au, 0x2165131Cu, 0x0B2DB261u, 0x124814A2u },
    [ITEM_RUBY] = { 0x0B2C125Au, 0x2165131Cu, 0x0B0DB261u, 0x124814A2u },
    [ITEM_TOPAZ] = { 0x0B2C125Au, 0x2165131Cu, 0x0B2DB261u, 0x124814A2u },
    [ITEM_PERIDOT] = { 0x134C149Au, 0x2371251Cu, 0x0B2DB4A2u, 0x124814A2u },
    [ITEM_AMETHYST] = { 0x0B2C12DAu, 0x2165131Cu, 0x0B4DB261u, 0x124914A2u },
    [ITEM_FLUORITE] = { 0x138C16DAu, 0x2371291Cu, 0x0B4DB723u, 0x124914A2u },
    [ITEM_AGATE] = { 0x138C16DAu, 0x2371291Cu, 0x0B2DB723u, 0x124914A2u },
    [ITEM_SAND_ROSE] = { 0x138C18DAu, 0x2370A91Cu, 0x0B4DB723u, 0x124814A2u },
    [ITEM_MOON_STONE] = { 0x138C18DAu, 0x2370A91Cu, 0x0B4DB723u, 0x124814A2u },
    [ITEM_MYTHIC_STONE] = { 0x138D98DAu, 0x2371A91Cu, 0x0B4DB723u, 0x124814A2u },
};
/* the Harvest Sprites, each his own (Chef, Nappy, Timid, Hoggy, Staid, Bold, Aqua) */
static const uint8_t sprite_column[NEW_ITEMS] = { [ITEM_ELLI_LEAVES] = 1, [ITEM_BLACK_GRASS] = 2, [ITEM_PINK_DIAMOND] = 3, [ITEM_DIAMOND] = 4, [ITEM_ALEXANDRITE] = 5, [ITEM_EMERALD] = 6, [ITEM_RUBY] = 7, [ITEM_TOPAZ] = 8, [ITEM_PERIDOT] = 9, [ITEM_AMETHYST] = 10, [ITEM_FLUORITE] = 11, [ITEM_AGATE] = 12, [ITEM_SAND_ROSE] = 13, [ITEM_MOON_STONE] = 14, [ITEM_MYTHIC_STONE] = 15 };
static const char sprite_likes[7][16] = {
    "032111011221222",
    "033333333333332",
    "031111111001112",
    "033333333333333",
    "031111111001112",
    "032112222022202",
    "010000000000000",
};
#define TASTES 0x80054BC8u
#define TASTE_ROWS 0x800C7AF8u      /* 16 bytes each, in the instructions of 800C7AC0 (a number of rows after TASTES) */
uint32_t new_item_sprite_likes(uint32_t like, uint32_t sprite, int item) {
    int n = number((uint32_t)item), who = (int)((sprite - 0x8007A638u) / 0xF8u);
    return n < 0 || !sprite_column[n] || who < 0 || who > 6 ? like : (uint32_t)(sprite_likes[who][sprite_column[n] - 1] - '0');
}

/* the first try of them had other numbers */
#define OLD_ITEM 8432u
void new_items_renumber(void) {
    static const struct { uint32_t at, n, step; } where[] = { { 0x80071A8A, 1, 6 }, { 0x80071AC0, 8, 6 }, { 0x80070D42, 64, 6 }, { 0x80071042, 64, 6 }, { RECIPES, 80, 22 } };
    for (unsigned w = 0; w < sizeof where / sizeof *where; w++)
        for (uint32_t i = 0; i < where[w].n; i++) {
            uint32_t at = where[w].at + i * where[w].step, id = MEM_R16(at);
            if (id >= OLD_ITEM && id < OLD_ITEM + OLD_NEW) MEM_W16(at, (uint16_t)(id - OLD_ITEM + NEW_ITEM));
        }
}

/* ------------------------------------------------------------------ the records */
void new_items_tick(void) {
    static unsigned ticks;
    if (!(ticks++ & 63)) new_items_renumber();
    uint32_t rows = TASTE_ROWS;
    __asm__("" : "+r"(rows));                       /* (else gcc makes one address of tastes - TASTE_ROWS, which a .3dsx can't hold: it would not load) */
    for (uint32_t i = 0; i < NEW_ITEMS; i++) {
        const New *n = &news[i];
        uint32_t to = TABLE + (NEW_ITEM + i) * 40, from = TABLE + n->like * 40u;
        for (uint32_t k = 0; k < 40; k += 4) {
            uint32_t v = MEM_R32(from + k);
            if (k == 0 && i >= ITEM_ADZUKI_SEEDS && i <= ITEM_SUNSWEET_SEEDS) v = (v & 0xFFFFFFu) | (22 + i - ITEM_ADZUKI_SEEDS) << 24;      /* (its row of the crops: crops.c) */
            if (k == 16) v = (uint32_t)n->price << 16;                  /* not bought, sold for */
            if (k == 32 && n->stamina) v = (v & 0xFFFF0000u) | (uint8_t)n->stamina | (uint32_t)(uint8_t)n->tired << 8;
            if (k == 12 && (i < ITEM_EGG_P || (i > ITEM_YARN_X && i < ITEM_ADZUKI_SEEDS))) v = (v & 0xFFFFu) | (sprite_column[i] ? (TASTE_ROWS - TASTES) / 16 + i : 0xFFFFu) << 16;
            if (MEM_R32(to + k) != v) MEM_W32(to + k, v);
        }
        for (uint32_t k = 0; k < 4; k++) if (MEM_R32(rows + i * 16 + k * 4) != tastes[i][k]) MEM_W32(rows + i * 16 + k * 4, tastes[i][k]);
    }
    crops_tick();
    try_give();
}

/* ------------------------------------------------------------------ where they are asked for */
static uint32_t picture_sector(uint32_t i) { return i < OLD_NEW ? PICTURE_BLOCK * 4 + i : PICTURE_BLOCK_2 * 4 + i - OLD_NEW; }
/* the place of a picture just made: ours are elsewhere */
uint32_t item_picture_at(uint32_t at) {
    uint32_t k = (at - PICTURES_AT) >> 11;
    if (at < PICTURES_AT || k < NEW_ITEM || k >= NEW_ITEM + NEW_ITEMS) return at;
    if (k - NEW_ITEM >= DISC_ITEMS) return beyond() + (BEYOND_PICTURES + k - NEW_ITEM) * 2048u;
    return MEM_R32(FILE_START(TEXTS)) + (picture_sector(k - NEW_ITEM) << 11);
}

/* entry of 80014CBC (a0 the file, a1 the place in it) */
uint32_t item_text_at(uint32_t file, uint32_t at) {
    int n = file == TEXTS ? number(at / TEXT_SIZE) : -1;
    if (n >= DISC_ITEMS) return beyond() - MEM_R32(FILE_START(TEXTS)) + (uint32_t)n * TEXT_SIZE + at % TEXT_SIZE;
    return n < 0 ? at : text_place[n] * 2048u + at % TEXT_SIZE;
}

/* one more piece of 80 pictures when some of ours are carried or stored (800F7864: v1 the next piece) */
static int some_kept(void) {
    static const struct { uint32_t at, n; } where[] = { { 0x80071A8A, 1 }, { 0x80071AC0, 8 }, { 0x80070D42, 64 }, { 0x80071042, 64 },
        { 0x80070EC2, 64 }, { 0x8009C000, 64 }, { 0x80071A84, 1 }, { 0x80071A90, 8 }, { 0x800712C2, 8 } };
    for (unsigned w = 0; w < sizeof where / sizeof *where; w++)
        for (uint32_t i = 0; i < where[w].n; i++) if ((where[w].at != 0x800712C2 || basket_box()) && number(MEM_R16(where[w].at + i * 6)) >= 0) return 1;
    for (uint32_t i = 0; i < 80; i++) if (number(MEM_R16(RECIPES + i * 22)) >= 0) return 1;
    return 0;
}
uint32_t item_pieces(uint32_t more, uint32_t next) { return (int16_t)next == 400 && some_kept() ? 1u : more; }
uint32_t item_piece(uint32_t first) { return (int16_t)first == 400 ? NEW_ITEM : first; }

/* 800F6C28: a menu loads the picture of one thing by itself (800F6A24, what was not kept anywhere when it opened: the
 * shed's stone). The game notes its size alone there, and what goes from the menu to the hands was drawn from its
 * corner, to the right and below; here as the pieces do (800F7458: where it stands, and the broken picture).
 * rec: the menu's record of it; at: the tables of the picture (80015704) */
void menu_picture_places(uint32_t rec, uint32_t at) {
    uint32_t rects = MEM_R32(at + 28), parts = MEM_R32(at + 32), frames = MEM_R32(at + 36), list = MEM_R32(at + 40), cells = MEM_R32(at + 44);
    for (uint32_t k = 0; k < 2; k++) {
        uint32_t h = MEM_R16(cells + MEM_R16(list + 2 + k * 4));
        if (h > 0xFFFD) continue;
        uint32_t e = parts + h * 4, f = frames + MEM_R16(e + 2) + (uint32_t)((int16_t)MEM_R16(e) * 12 - 12), r = rects + MEM_R16(f) * 8;
        MEM_W16(rec + 8 + k * 4, (uint16_t)(MEM_R16(r + 4) << 2));
        MEM_W16(rec + 10 + k * 4, MEM_R16(r + 6));
        MEM_W16(rec + 16 + k * 4, MEM_R16(f + 4));
        MEM_W16(rec + 18 + k * 4, MEM_R16(f + 6));
        if (k) { MEM_W16(rec + 4, MEM_R16(rec)); MEM_W16(rec + 6, (uint16_t)(MEM_R16(rec + 2) + 32)); }
    }
}

/* ------------------------------------------------------------------ the sectors */
static uint16_t half(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t word(const uint8_t *p) { return half(p) | (uint32_t)half(p + 2) << 16; }

/* the other item's colours by how light they are, along ours; of the Elli Leaves (Bodigizer XL's jar) only
 * what is in the jar, the blue */
/* (of the animals' products not the red letters, nor the ground under the milk) */
static const New golden = { .ramp = { { 152, 124, 32 }, { 232, 208, 104 }, { 255, 248, 208 } } };       /* the golden ones too, softer than the game's (bestgoods) */
/* The mayonnaises, all six, are the jam's jar (JAR) with what is in it in their colour and their letter on the label:
 * the game's bags and its golden bottle are hard to tell for what they are */
#define JAR 187
static const New plain_mayo = { .ramp = { { 152, 120, 72 }, { 212, 184, 124 }, { 244, 226, 176 } } };
static int mayo(int id) { return id >= 136 && id <= 138 ? id - 136 : id == 229 ? 3 : id == (int)NEW_ITEM + ITEM_MAYO_P ? 4 : id == (int)NEW_ITEM + ITEM_MAYO_X ? 5 : -1; }
int item_icon(int id) { return g_cfg.bestgoods && ((id >= 290 && id <= 292) || id == 134) ? 232 : g_cfg.bestgoods && mayo(id) >= 0 ? JAR : egg_kind(id) >= 0 ? 232 : item_is_new(id) ? news[id - (int)NEW_ITEM].icon : id; }
static int product(const New *n) { return n == &golden || (n >= &news[ITEM_EGG_P] && n <= &news[ITEM_YARN_X]); }
static int stays(const New *n, uint16_t c) { return !c || (product(n) && ((c & 31) > (c >> 5 & 31) * 2 + 4 || (c & 0x7FFF) == 0x5B3C)) || (n == &news[ITEM_ELLI_LEAVES] && (c >> 10 & 31) < (c & 31) + 7); }
/* the eggs from the golden one on (0 golden, 1 P, 2 X; egg_kind), and the stones like them (3 Agate, 4 Fluorite,
 * 5 Alexandrite; round, 6 the Goddess Jewel, 7 the Kappa Jewel): the golden one's picture, its glint kept, by how light its colours are */
void egg_colours(int kind, const uint16_t *from, uint16_t *to) {
    static const uint8_t RICH[8][4][3] = { { { 130, 78, 8 }, { 224, 158, 28 }, { 255, 220, 96 }, { 255, 252, 226 } },
        { { 118, 112, 140 }, { 202, 196, 206 }, { 246, 240, 226 }, { 255, 255, 255 } },
        { { 120, 12, 52 }, { 222, 48, 96 }, { 255, 132, 160 }, { 255, 238, 242 } },
        { { 116, 48, 16 }, { 188, 92, 32 }, { 232, 152, 72 }, { 254, 236, 192 } },
        { { 64, 112, 28 }, { 124, 172, 52 }, { 188, 216, 104 }, { 250, 254, 220 } },
        { { 12, 64, 44 }, { 28, 116, 76 }, { 84, 172, 124 }, { 220, 246, 228 } },
        { { 84, 108, 148 }, { 148, 180, 212 }, { 204, 226, 240 }, { 250, 253, 255 } },
        { { 28, 96, 40 }, { 72, 164, 72 }, { 148, 212, 112 }, { 244, 252, 216 } } };
    int light[16], lo = 999, hi = 0;
    for (int i = 0; i < 16; i++) {
        light[i] = (from[i] & 31) * 3 + (from[i] >> 5 & 31) * 6 + (from[i] >> 10 & 31);
        if (!from[i]) continue;
        if (light[i] < lo) lo = light[i];
        if (light[i] > hi) hi = light[i];
    }
    for (int i = 0; i < 16; i++) {
        if (!from[i]) { to[i] = 0; continue; }
        int t = hi > lo ? (light[i] - lo) * 768 / (hi - lo) : 384, out = 0x8000;
        if (t > 767) t = 767;
        const uint8_t *a = RICH[kind][t >> 8], *b = RICH[kind][(t >> 8) + 1];
        for (int k = 0; k < 3; k++) out |= ((a[k] + (b[k] - a[k]) * (t & 255) / 256) >> 3) << k * 5;
        to[i] = (uint16_t)out;
    }
}
static uint16_t colour(const New *n, uint16_t c, int lo, int hi) {
    int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31, l = r * 3 + g * 6 + b;
    if (stays(n, c)) return c;
    int t = hi > lo ? (l - lo) * 512 / (hi - lo) : 256, out = c & 0x8000;
    const uint8_t *from = n->ramp[t >= 256], *to = n->ramp[t >= 256 ? 2 : 1];
    if (t >= 256) t -= 256;
    for (int k = 0; k < 3; k++) out |= ((from[k] + (to[k] - from[k]) * t / 256) >> 3) << k * 5;
    return (uint16_t)(out ? out : 0x8000);
}

/* A picture of the pack (8 bits of a run's length, the runs) as it is, 4 bits a dot; and the pack with its two
 * pictures written so (4), which there is room for */
static uint8_t dots[2][512];
static int open_pack(const uint8_t *pack) {
    uint32_t p = 4;
    if (half(pack + 2) != 3) return 0;
    p += 12 + (((word(pack + p) & 0xFFFFFF) + 3) & ~3u);
    for (int i = 0; i < 2; i++) {
        int all = half(pack + p + 8) * 2 * half(pack + p + 10);
        const uint8_t *q = pack + p + 12;
        if (all > 512 || pack[p + 3]) return 0;
        for (int k = 0; k < all;) {
            int c = *q++, same = c < 128, run = same ? c : 256 - c;
            if (!run) return 0;
            for (int j = 0; j < run && k < all; j++) dots[i][k++] = q[same ? 0 : j];
            q += same ? 1 : run;
        }
        p += 12 + (((word(pack + p) & 0xFFFFFF) + 3) & ~3u);
        if (p > 2048 - 256) return 0;
    }
    return 1;
}
static void close_pack(uint8_t *pack) {
    uint32_t p = 4 + 12 + (((word(pack + 4) & 0xFFFFFF) + 3) & ~3u), old = p + 12 + (((word(pack + p) & 0xFFFFFF) + 3) & ~3u);
    uint8_t head[2][12];
    memcpy(head[0], pack + p, 12);
    memcpy(head[1], pack + old, 12);
    for (int i = 0; i < 2; i++) {
        uint32_t all = half(head[i] + 8) * 2u * half(head[i] + 10);
        if (p + 12 + all > 2048 - 256) return;
        head[i][0] = (uint8_t)all; head[i][1] = (uint8_t)(all >> 8); head[i][2] = 0; head[i][3] = 4;
        memcpy(pack + p, head[i], 12);
        memcpy(pack + p + 12, dots[i], all);
        p += 12 + ((all + 3) & ~3u);
    }
}
static void letter(char ch, int x0, int y0, int ink, int paper) {
    static const struct { char ch; const char *rows[5]; } LETTERS[] = {
        { 'S', { ".####", "#....", ".###.", "....#", "####." } }, { 'M', { "#...#", "##.##", "#.#.#", "#...#", "#...#" } }, { 'L', { "#....", "#....", "#....", "#....", "####." } },
        { 'G', { ".####", "#....", "#..##", "#...#", ".###." } }, { 'P', { ".###.", ".#..#", ".###.", ".#...", ".#..." } }, { 'X', { "#...#", ".#.#.", "..#..", ".#.#.", "#...#" } } };
    for (size_t i = 0; i < sizeof LETTERS / sizeof LETTERS[0]; i++)
        for (int y = 0; y < 5 && LETTERS[i].ch == ch; y++)
            for (int x = 0; x < 6; x++) {
                uint8_t *two = &dots[1][(y0 + y) * 16 + (x0 + x) / 2];
                int v = x < 5 && LETTERS[i].rows[y][x] == '#' ? ink : paper, high = ((x0 + x) & 1) * 4;
                *two = (uint8_t)((*two & ~(15 << high)) | v << high);
            }
}
/* the golden milk's jar says G: P and X say theirs */
static void milk_letter(const New *n, uint8_t *pack) {
    if ((n != &news[ITEM_MILK_P] && n != &news[ITEM_MILK_X]) || !open_pack(pack)) return;
    letter(n == &news[ITEM_MILK_X] ? 'X' : 'P', 13, 14, 2, 14);
    close_pack(pack);
}

/* the jam's jar (the 2048 bytes of its picture) made a mayonnaise's */
static void make_mayo(int kind, uint8_t *b) {
    const New *n = kind < 3 ? &plain_mayo : kind == 3 ? &golden : &news[kind == 4 ? ITEM_MAYO_P : ITEM_MAYO_X];
    uint8_t *pack = b + 256, *pal = pack + 16;
    static const uint8_t jam[6] = { 1, 2, 5, 4, 6, 3 };             /* from dark to light; 3 is the letter's */
    if (pack[0] != 0x0D || !open_pack(pack)) return;
    for (int i = 0; i < 2; i++) for (int k = 0; k < 512; k++) {
        int lo = dots[i][k] & 15, hi = dots[i][k] >> 4;
        dots[i][k] = (uint8_t)((lo == 3 ? 5 : lo) | (hi == 3 ? 5 : hi) << 4);
    }
    letter("SMLGPX"[kind], 13, 20, 3, 15);
    close_pack(pack);
    for (int k = 1; k < 16; k++) {
        int c = half(pal + k * 2), at = -1, rgb[3];
        for (int j = 0; j < 5; j++) if (jam[j] == k) at = j;
        if (at >= 0) for (int j = 0; j < 3; j++) rgb[j] = at < 2 ? n->ramp[0][j] + (n->ramp[1][j] - n->ramp[0][j]) * at / 2 : n->ramp[1][j] + (n->ramp[2][j] - n->ramp[1][j]) * (at - 2) / 2;
        else if (k == 3) { rgb[0] = 176; rgb[1] = 48; rgb[2] = 24; }
        else {                                      /* the glass, the lid and the label: grey, not the jam's pink */
            int l = ((c & 31) + (c >> 5 & 31) * 2 + (c >> 10 & 31)) * 2;
            rgb[0] = l + 14 > 255 ? 255 : l + 14; rgb[1] = l + 12 > 255 ? 255 : l + 12; rgb[2] = l;
            if (k == 15) { rgb[0] = 248; rgb[1] = 244; rgb[2] = 228; }
        }
        c = (c & 0x8000) | rgb[0] >> 3 | (rgb[1] >> 3) << 5 | (rgb[2] >> 3) << 10;
        pal[k * 2] = (uint8_t)c;
        pal[k * 2 + 1] = (uint8_t)(c >> 8);
    }
}

/* the two grey dots in the Bodigizer's blue, out of the Elli Leaves: a dot alone between two of the liquid is as the left */
static void elli_dots(const New *n, uint8_t *pack) {
    if (n != &news[ITEM_ELLI_LEAVES] || !open_pack(pack)) return;
    for (int i = 0; i < 2; i++) for (int k = 1; k < 1023; k++) {
        if (!(k & 31) || (k & 31) == 31) continue;
        int v[3];
        for (int j = 0; j < 3; j++) v[j] = dots[i][(k + j - 1) >> 1] >> ((k + j - 1) & 1) * 4 & 15;
#define LIQUID(x) (half(pack + 16 + (x) * 2) && !stays(n, half(pack + 16 + (x) * 2)))
        if (LIQUID(v[0]) && !LIQUID(v[1]) && LIQUID(v[2])) dots[i][k >> 1] = (uint8_t)((dots[i][k >> 1] & ~(15 << (k & 1) * 4)) | v[0] << (k & 1) * 4);
    }
    close_pack(pack);
}

static void paint(const New *n, uint8_t *b) {
    elli_dots(n, b + 256);
    milk_letter(n, b + 256);
    uint8_t *pack = b + 256;
    uint32_t p = 4, size = 2048 - 256;
    for (int i = 0; i < half(pack + 2) && p + 12 < size; i++) {
        uint32_t s = word(pack + p) & 0xFFFFFF;
        if (half(pack + p + 10) == 1 && s == 32 && p + 44 <= size) {    /* the palette, as it is */
            uint8_t *q = pack + p + 12;
            int lo = 999, hi = 0;
            for (int k = 0; k < 16; k++) {
                uint16_t c = half(q + k * 2);
                int l = (c & 31) * 3 + (c >> 5 & 31) * 6 + (c >> 10 & 31);
                if (stays(n, c)) continue;
                if (l < lo) lo = l;
                if (l > hi) hi = l;
            }
            for (int k = 0; k < 16; k++) {
                uint16_t c = colour(n, half(q + k * 2), lo, hi);
                q[k * 2] = (uint8_t)c;
                q[k * 2 + 1] = (uint8_t)(c >> 8);
            }
        }
        p += 12 + ((s + 3) & ~3u);
    }
}

static void put_half(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
/* an egg's picture: its colours, and a star where the shell shines */
static void paint_egg(int kind, uint8_t *b) {
    uint8_t *pack = b + 256, *pal = pack + 16;
    uint16_t was[16], now[16];
    if (pack[0] != 0x0D || !open_pack(pack)) return;
    for (int i = 0; i < 16; i++) was[i] = half(pal + i * 2);
    egg_colours(kind, was, now);
    int best = 1, next = 1;
#define LIGHT(c) (((c) & 31) * 3 + ((c) >> 5 & 31) * 6 + ((c) >> 10 & 31))
    for (int i = 1; i < 16; i++) if (LIGHT(was[i]) > LIGHT(was[best])) best = i;
    for (int i = 1; i < 16; i++) if (i != best && (next == best || LIGHT(was[i]) > LIGHT(was[next]))) next = i;
    int x0 = 32, y0 = 32;                           /* (the second picture is the whole one, 32 by 32) */
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) if (dots[1][y * 16 + x / 2] >> (x & 1) * 4 & 15) { if (x < x0) x0 = x; if (y < y0) y0 = y; }
    if (x0 < 24 && y0 < 22) for (int k = 0; k < 9; k++) {
        static const int8_t STAR[9][2] = { { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 0, 2 }, { 0, -2 }, { 2, 0 }, { -2, 0 } };
        int x = x0 + 4 + STAR[k][0], y = y0 + 5 + STAR[k][1], v = k < 5 ? best : next;
        uint8_t *two = &dots[1][y * 16 + x / 2];
        if (*two >> (x & 1) * 4 & 15) *two = (uint8_t)((*two & ~(15 << (x & 1) * 4)) | v << (x & 1) * 4);
    }
    close_pack(pack);
    for (int i = 0; i < 16; i++) put_half(pal + i * 2, now[i]);
}

/* ours, drawn: over whatever picture is there. It stands as high as that one did (the tables before the pack: +16 the
 * rectangles, +24 the pieces, 12 bytes each: the rectangle, the palette, x, y) */
#include "item_art.h"
#include "sprinkler_art.h"
static const Art *art_of(int id) {
    if (id < (int)NEW_ITEM && !g_cfg.bestgoods) return NULL;
    for (size_t i = 0; i < sizeof ARTS / sizeof *ARTS; i++) if (ARTS[i].id == id) return &ARTS[i];
    static const struct { const uint16_t *pal; const uint8_t *dots; } OWN[] = { { SPRINKLER_PAL[0], SPRINKLER_DOTS }, { SPRINKLER_PAL[1], SPRINKLER_DOTS },
        { SPRINKLER_PAL[2], SPRINKLER_DOTS } };
    unsigned k = (unsigned)(id - (int)NEW_ITEM - ITEM_SPRINKLER_1);
    if (k < sizeof OWN / sizeof *OWN && OWN[k].pal) {
        static Art own;
        own.id = (uint16_t)id;
        memcpy(own.pal, OWN[k].pal, sizeof own.pal);
        memcpy(own.whole, OWN[k].dots, 512);
        memcpy(own.broken, OWN[k].dots, 512);
        return &own;
    }
    return NULL;
}
static int foot(const uint8_t *px) {
    for (int k = 511; k >= 0; k--) if (px[k]) return k / 16;
    return 31;
}
/* ... and in the middle of its 32 rows, as the game's are: the menus draw it from its corner, whatever stands below it */
static int to_middle(const uint8_t *from, uint8_t *to) {
    int top = 0, low = foot(from), up;
    while (top < low && !memcmp(from + top * 16, (const uint8_t[16]){ 0 }, 16)) top++;
    up = (top + low - 31) / 2;
    memset(to, 0, 512);
    for (int y = top; y <= low; y++) memcpy(to + (y - up) * 16, from + y * 16, 16);
    return up;
}
static void put_art(const Art *a, uint8_t *b) {
    uint8_t whole[512];
    int up = to_middle(a->whole, whole);
    uint8_t *pack = b + 256;
    int n = half(pack + 2), high = -1;
    uint32_t rects = word(b + 16), pieces = word(b + 24), p = 4 + 12 + (((word(pack + 4) & 0xFFFFFF) + 3) & ~3u);
    if (pack[0] != 0x0D || n < 2 || n > 3 || (word(pack + 4) & 0xFFFFFF) != 32 || rects > 200 || pieces > 200) return;
    if (n == 3 && open_pack(pack)) {
        high = foot(dots[half(pack + p + 6) ? 1 : 0]);
    }
    for (int i = 0; i < n - 1; i++) {
        uint8_t *q = b + pieces + i * 12, *r = b + rects + half(q) * 8;
        if (half(r + 6) == 1) continue;             /* (the palette's) */
        if (half(r + 2)) { put_half(r + 4, 8); put_half(r + 6, 32); put_half(q + 4, -16); put_half(q + 6, -22); }
        else put_half(q + 6, (int16_t)half(q + 6) + (high >= 0 ? high - foot(whole) : up));
    }
    for (int i = 0; i < n - 1; i++, p += 12 + 512) {
        static const uint8_t HEAD[12] = { 0, 2, 0, 4, 0x40, 1, 0, 0, 8, 0, 32, 0 };        /* 512 bytes as they are, at (320, 0) */
        memcpy(pack + p, HEAD, 12);
        if (i) pack[p + 6] = 32;
        memcpy(pack + p + 12, i ? a->broken : whole, 512);
    }
    for (int i = 0; i < 16; i++) put_half(pack + 16 + i * 2, a->pal[i]);
}

/* the goods and the things drawn (item_art.h); broken, the picture that was there in the nearest of its colours */
static const Good *good_of(int id) {
    if (id < (int)NEW_ITEM && !g_cfg.bestgoods) return NULL;
    for (size_t i = 0; i < sizeof GOODS / sizeof *GOODS; i++) if (GOODS[i].id == id) return &GOODS[i];
    return NULL;
}
int item_has_art(int id) { return good_of(id) != NULL; }
/* broken, a thing like no other of the game is the shards of its plain one (NO_LIKE), from dark to light in its own colours; the
 * treasure in those of its chest */
#define NO_LIKE 97
static int light_of(uint16_t c) { return (c & 31) * 3 + (c >> 5 & 31) * 6 + (c >> 10 & 31); }
static void shades(const Good *g, const uint8_t *pack, uint8_t *near) {
    uint8_t own[16];
    int n = 0, lo = 999, hi = 0;
    for (int k = 1; k < 16; k++) {
        int r = g->pal[k] & 31, gr = g->pal[k] >> 5 & 31, bl = g->pal[k] >> 10 & 31, j = n;
        if (!(g->pal[k] & 0x7FFF) || (g->id == NEW_ITEM + ITEM_PIRATE_TREASURE && (r * 2 < gr * 3 || r * 2 < bl * 3))) continue;
        for (; j > 0 && light_of(g->pal[own[j - 1]]) > light_of(g->pal[k]); j--) own[j] = own[j - 1];
        own[j] = (uint8_t)k;
        n++;
    }
    for (int i = 1; i < 16; i++) { uint16_t c = half(pack + 16 + i * 2); if (!c) continue; if (light_of(c) < lo) lo = light_of(c); if (light_of(c) > hi) hi = light_of(c); }
    for (int i = 1; i < 16 && n; i++) { uint16_t c = half(pack + 16 + i * 2); if (c) near[i] = own[hi > lo ? (light_of(c) - lo) * (n - 1) / (hi - lo) : 0]; }
}
static void put_good(const Good *g, uint8_t *b) {
    uint8_t *pack = b + 256;
    Art a;
    uint8_t near[16] = { 0 };
    a.id = g->id;
    memcpy(a.pal, g->pal, sizeof a.pal);
    memcpy(a.whole, g->dots, 512);
    memcpy(a.broken, g->dots, 512);
    if (g->id == NEW_ITEM + ITEM_STONE_POST) {      /* (it breaks as a stone does) */
        static uint8_t stone[2352];
        uint32_t base = MEM_R32(A_FILE_LBA);
        pack = base && cdrom_read_sector_raw(base + (PICTURES_AT >> 11) + 58, stone) ? stone + 24 + 256 : NULL;
    }
    if (pack && pack[0] == 0x0D && open_pack(pack)) {
        uint32_t p = 4 + 12 + (((word(pack + 4) & 0xFFFFFF) + 3) & ~3u), p2 = p + 12 + (((word(pack + p) & 0xFFFFFF) + 3) & ~3u);
        int broken = half(pack + p + 6) ? 0 : 1, w = half(pack + (broken ? p2 : p) + 8) * 4, h = half(pack + (broken ? p2 : p) + 10), most = 256;
        for (int i = 1; i < 16; i++) {
            uint16_t c = half(pack + 16 + i * 2);
            int best = 1 << 30;
            if (!c) continue;
            for (int k = 1; k < 16; k++) {
                int d = 0;
                for (int j = 0; j < 15; j += 5) { int v = (c >> j & 31) - (g->pal[k] >> j & 31); d += v * v; }
                if (k > 1 && g->pal[k] == 0x8000 && g->pal[k - 1] == 0x8000) break;
                if (d < best) { best = d; near[i] = (uint8_t)k; }
            }
        }
        if (g->id >= NEW_ITEM && item_icon(g->id) == NO_LIKE) shades(g, pack, near);
        if (mayo(g->id) >= 0) most = 168;                       /* (the jam's jar is bigger than ours; the eggs' sizes) */
        else if (g->id == 290) most = 190;
        else if (g->id == 291) most = 224;
        /* it has its own size, on the ground in the middle of ours */
        int wide = w * most / 256, high = h * most / 256, left = 16 - wide / 2, top = 28 - high < 0 ? 0 : 28 - high;
        memset(a.broken, 0, 512);
        for (int y = 0; y < high && top + y < 32; y++) for (int x = 0; x < wide; x++) {
            int from = (y * 256 + 128) / most * w + (x * 256 + 128) / most, v = near[dots[broken][from / 2] >> (from & 1) * 4 & 15], to = (top + y) * 32 + left + x;
            if (left + x >= 0 && left + x < 32) a.broken[to / 2] |= (uint8_t)(v << (to & 1) * 4);
        }
    }
    put_art(&a, b);
}
/* the whole picture of a thing, 32 by 32 dots of 4 bits, and its colours */
int item_dots(int id, uint8_t *whole, uint16_t *pal) {
    static uint8_t raw[2352];
    const Good *g = good_of(id);
    uint32_t base = MEM_R32(A_FILE_LBA);
    if (g) { memcpy(whole, g->dots, 512); memcpy(pal, g->pal, 32); return 1; }
    if (id >= (int)NEW_ITEM || !base || !cdrom_read_sector_raw(base + (PICTURES_AT >> 11) + (uint32_t)id, raw)) return 0;
    uint8_t *pack = raw + 24 + 256;
    if (pack[0] != 0x0D || !open_pack(pack)) return 0;
    uint32_t p = 4 + 12 + (((word(pack + 4) & 0xFFFFFF) + 3) & ~3u);
    memcpy(whole, dots[half(pack + p + 6) ? 1 : 0], 512);
    for (int i = 0; i < 16; i++) pal[i] = half(pack + 16 + i * 2);
    return 1;
}

/* the egg-like stones: the egg, and its shards for the ground */
static int stone_kind(int id) {
    int n = id - (int)NEW_ITEM;
    return n == ITEM_AGATE ? 3 : n == ITEM_FLUORITE ? 4 : n == ITEM_ALEXANDRITE ? 5 : n == ITEM_GODDESS_JEWEL ? 6 : n == ITEM_KAPPA_JEWEL ? 7 : -1;
}
static void paint_stone(int kind, uint8_t *b) {
    uint8_t *pack = b + 256;
    uint16_t was[16];
    Art a;
    if (pack[0] != 0x0D || !open_pack(pack)) return;
    memset(&a, 0, sizeof a);
    for (int i = 0; i < 16; i++) was[i] = half(pack + 16 + i * 2);
    egg_colours(kind, was, a.pal);
    if (kind >= 6) {                                /* a ball; thrown it stays one */
        for (size_t i = 0; i < sizeof ROUND / sizeof *ROUND; i++) {
            int to = ROUND[i][0], of = ROUND[i][1], v = dots[1][of / 2] >> (of & 1) * 4 & 15;
            a.whole[to / 2] |= (uint8_t)(v << (to & 1) * 4);
            to += 4 * 32;
            a.broken[to / 2] |= (uint8_t)(v << (to & 1) * 4);
        }
        put_art(&a, b);
        return;
    }
    memcpy(a.whole, dots[1], 512);
    for (size_t i = 0; i < sizeof SHARDS / sizeof *SHARDS; i++) {
        int to = SHARDS[i][0], of = SHARDS[i][1];
        a.broken[to / 2] |= (uint8_t)((a.whole[of / 2] >> (of & 1) * 4 & 15) << (to & 1) * 4);
    }
    put_art(&a, b);
}
/* the ring of light round the Teleport Stone, behind it above and before it below: the two colours the stone uses least
 * are given up for it */
static void halo(uint8_t *b) {
    uint8_t *pack = b + 256, *pal = pack + 16, *px;
    uint32_t p = 4 + 12 + (((word(pack + 4) & 0xFFFFFF) + 3) & ~3u);
    int used[16] = { 0 }, out[2] = { 0, 0 }, light[16], x0 = 32, x1 = 0, y0 = 32, y1 = 0;
    if (pack[0] != 0x0D || !open_pack(pack)) return;
    px = dots[half(pack + p + 6) ? 1 : 0];
#define DOT(i) (px[(i) / 2] >> ((i) & 1) * 4 & 15)
#define SET(i, v) (px[(i) / 2] = (uint8_t)((px[(i) / 2] & ~(15 << ((i) & 1) * 4)) | (v) << ((i) & 1) * 4))
    for (int i = 0; i < 1024; i++) {
        int v = DOT(i), x = i & 31, y = i >> 5;
        if (!v) continue;
        used[v]++;
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    for (int i = 0; i < 16; i++) light[i] = LIGHT(half(pal + i * 2));
    for (int k = 0; k < 2; k++) {
        int least = 0, near = 0;
        for (int i = 1; i < 16; i++) if (i != out[0] && half(pal + i * 2) && (!least || used[i] < used[least])) least = i;
        out[k] = least;
        for (int i = 1; i < 16; i++) if (i != out[0] && i != least && half(pal + i * 2) && (!near || abs(light[i] - light[least]) < abs(light[near] - light[least]))) near = i;
        for (int d = 0; d < 2; d++) for (int i = 0; i < 1024; i++) {
            uint8_t *q = &dots[d][i / 2];
            if ((*q >> (i & 1) * 4 & 15) == least) *q = (uint8_t)((*q & ~(15 << (i & 1) * 4)) | near << (i & 1) * 4);
        }
        used[near] += used[least];
    }
    /* (in 256ths; 14.5 by 5.2 dots, leaning a little) */
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        int dx = x * 256 - (x0 + x1) * 128, dy = y * 256 - (y0 + y1) * 128 - 384 + dx * 16 / 100;
        int u = dx * 10 / 145, v = dy * 10 / 52, r = u * u + v * v;             /* 256 squared at the ring */
        if (r < 41943 || r > 73636 || (dy <= 0 && DOT(y * 32 + x))) continue;
        SET(y * 32 + x, r >= 48470 && r < 64232 ? out[1] : out[0]);
    }
    close_pack(pack);
    put_half(pal + out[0] * 2, 0x8000 | 214 >> 3 | (174 >> 3) << 5 | (83 >> 3) << 10);
    put_half(pal + out[1] * 2, 0x8000 | 240 >> 3 | (238 >> 3) << 5 | (212 >> 3) << 10);
}

/* the colours of a picture, each changed as a crop's plant's (crops.c) */
static void tint(int kind, uint8_t *b) {
    uint8_t *pack = b + 256;
    uint32_t p = 4;
    for (int i = 0; i < half(pack + 2) && p + 12 < 2048 - 256; i++) {
        uint32_t s = word(pack + p) & 0xFFFFFF;
        if (half(pack + p + 10) == 1 && s == 32) for (uint32_t k = 0; k < 16; k++) put_half(pack + p + 12 + k * 2, crop_colour(kind, half(pack + p + 12 + k * 2)));
        p += 12 + ((s + 3) & ~3u);
    }
}

static int is_golden(uint32_t id) { return g_cfg.bestgoods && (id >= 227 && id <= 231); }
/* the picture of item_icon(id) made this thing's */
void item_paint(int id, uint8_t *b) {
    const Good *g = good_of(id);
    const Art *a = g ? NULL : art_of(id);
    if (g) put_good(g, b);
    else if (a) put_art(a, b);
    else if (stone_kind(id) >= 0) paint_stone(stone_kind(id), b);
    else if (egg_kind(id) >= 0) paint_egg(egg_kind(id), b);
    else if (g_cfg.bestgoods && mayo(id) >= 0) make_mayo(mayo(id), b);
    else if (id == (int)NEW_ITEM + ITEM_SUNSWEET_SEEDS) tint(3, b);
    else if (item_is_new(id)) {
        paint(&news[id - (int)NEW_ITEM], b);
        if (id == (int)NEW_ITEM + ITEM_TELEPORT_STONE) halo(b);
    }
    else if (is_golden((uint32_t)id)) paint(&golden, b);
}

static int glyph(char ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return 0x20 + ch - 'a';
    if (ch >= '0' && ch <= '9') return 0x40 + ch - '0';
    switch (ch) {
    case '\n': return 0xFFFE; case '-': return 0x69; case '.': return 0x6C; case ',': return 0x8C;
    case '\'': return 0x8D;   case '?': return 0x62; case '!': return 0x63;
    default: return 0x0FFD;
    }
}
static void words(const New *n, uint8_t *b) {
    uint32_t k = 0;
#define PUT(g) (b[k] = (uint8_t)(g), b[k + 1] = (uint8_t)((g) >> 8), k += 2)
    memset(b, 0, 2048);
    PUT(0x0FF3);
    for (const char *s = n->name; *s; s++) PUT(glyph(*s));
    PUT(0xFFFE);
    for (const char *s = n->text; *s; s++) PUT(glyph(*s));
    PUT(0xFFFF);
}

/* a sector was read (its 2352 bytes): the dummies' are ours */
void new_item_sector(uint32_t lba, uint8_t *raw) {
    static uint8_t made[NEW_ITEMS][2048], have[NEW_ITEMS];
    uint32_t base = MEM_R32(A_FILE_LBA), texts = MEM_R32(FILE_START(TEXTS)) >> 11;
    static int plain;                               /* (one of them read for ours: as the game's) */
    if (base && lba - base - (PICTURES_AT >> 11) < 372) {
        int id = (int)(lba - base - (PICTURES_AT >> 11));
        if (plain || raw[24 + 256] != 0x0D || raw[24 + 257] != 0x10) return;
        if (item_icon(id) != id) {
            static uint8_t jar[2352];
            plain = 1;
            int ok = cdrom_read_sector_raw(base + (PICTURES_AT >> 11) + (uint32_t)item_icon(id), jar);
            plain = 0;
            if (!ok) return;
            memcpy(raw + 24, jar + 24, 2048);
        }
        item_paint(id, raw + 24);
        return;
    }
    if (!base || !texts || lba < base + texts) return;
    uint32_t s = lba - base - texts;
    uint32_t i = s - PICTURE_BLOCK * 4 < OLD_NEW ? s - PICTURE_BLOCK * 4 : s - PICTURE_BLOCK_2 * 4 < DISC_ITEMS - OLD_NEW ? s - PICTURE_BLOCK_2 * 4 + OLD_NEW : NEW_ITEMS;
    if (i < NEW_ITEMS) {
        if (!have[i]) {
            static uint8_t other[2352];
            plain = 1;
            int ok = cdrom_read_sector_raw(base + (PICTURES_AT >> 11) + (uint32_t)item_icon((int)(NEW_ITEM + i)), other);
            plain = 0;
            if (!ok) return;
            memcpy(made[i], other + 24, 2048);
            if (made[i][256] != 0x0D || made[i][257] != 0x10) return;    /* not a picture: another file */
            item_paint((int)(NEW_ITEM + i), made[i]);
            have[i] = 1;
        }
        memcpy(raw + 24, made[i], 2048);
        return;
    }
    for (i = 0; i < DISC_ITEMS; i++) {
        uint32_t k = s - text_place[i];
        if (k > 3) continue;
        if (k == TEXT_AT >> 11) words(&news[i], raw + 24);
        else if (i >= OLD_NEW) {                    /* (as a dummy's: only its first sector has something) */
            static uint8_t dummy[2352];
            if (!k && cdrom_read_sector_raw(base + texts + text_place[0], dummy)) memcpy(raw + 24, dummy + 24, 2048);
            else memset(raw + 24, 0, 2048);
        }
        return;
    }
}

/* a sector past the end of every disc (raw: another's, for its head): 1 it is one of ours, made */
int new_item_beyond(uint32_t lba, uint8_t *raw) {
    static uint8_t other[2352];
    uint32_t s = lba - BEYOND, base = MEM_R32(A_FILE_LBA);
    if (lba < BEYOND || s >= BEYOND_PICTURES + NEW_ITEMS || !base) return 0;
    if (!cdrom_read_sector_raw(base + (PICTURES_AT >> 11) + 97, other)) return 0;           /* (its head, and the shape of a picture) */
    memcpy(raw, other, sizeof other);
    uint32_t at = lba + 150, msf[3] = { at / 4500, at / 75 % 60, at % 75 };          /* (the game looks where it says it is) */
    for (int i = 0; i < 3; i++) raw[12 + i] = (uint8_t)(msf[i] / 10 << 4 | msf[i] % 10);
    if (s >= BEYOND_PICTURES) {
        uint32_t i = s - BEYOND_PICTURES;
        if (i < DISC_ITEMS || !cdrom_read_sector_raw(base + (PICTURES_AT >> 11) + (uint32_t)news[i].icon, other)) return 0;
        memcpy(raw + 24, other + 24, 2048);
        item_paint((int)(NEW_ITEM + i), raw + 24);
        return 1;
    }
    memset(raw + 24, 0, 2048);
    if (s / 4 < DISC_ITEMS || s / 4 >= NEW_ITEMS) return 1;
    if (s % 4 == TEXT_AT >> 11) words(&news[s / 4], raw + 24);
    else if (s % 4 == 0 && cdrom_read_sector_raw(base + (MEM_R32(FILE_START(TEXTS)) >> 11) + text_place[0], other)) memcpy(raw + 24, other + 24, 2048);
    return 1;
}

/* entry of 80100A34 (a0 a dish; v0 where its name is, from 8005175C + the word 80054BBC): the list of the known ones
 * asks for ours too, and the game knows no name of them ("Err") */
#define NAMES 0x8001C780u           /* 32 bytes each */
int new_dish_name(CPU *c) {
    int n = number(c->r[4] & 0xFFFF);
    if (n < 0) return 0;
    uint32_t at = NAMES + (uint32_t)(n < ITEM_EGG_X ? 0 : (n - ITEM_EGG_X) / 2 % 7 + 1) * 32, k = 0;      /* (the dishes alone: eight places; shed.c's rocks are after them) */
    for (const char *s = news[n].name; *s && k < 30; s++, k += 2) MEM_W16(at + k, (uint16_t)glyph(*s));
    MEM_W16(at + k, 0xFFFF);
    c->r[2] = at - 0x8005175Cu - MEM_R32(0x80054BBCu);
    return 1;
}

/* ------------------------------------------------------------------ cooking */
/* entry of 80102BCC (a0 where the dish goes, a1 its number; v0 its place among the known ones, 255 a new
 * one, 254 it failed): Elli Leaves are of Bodigizer XL, Turbojolt XL, a Food fiasco and Black Grass; an egg, a
 * mayonnaise, a milk or a cheese X of the five other grades; and nothing else. For the game's own dishes a P or
 * an X is a golden one */
const uint16_t new_recipes[NEW_RECIPES][6] = { { ITEM_ELLI_LEAVES, 156, 158, 226, NEW_ITEM + ITEM_BLACK_GRASS },
        { ITEM_EGG_X, 290, 291, 292, 232, NEW_ITEM + ITEM_EGG_P }, { ITEM_MAYO_X, 136, 137, 138, 229, NEW_ITEM + ITEM_MAYO_P },
        { ITEM_MILK_X, 139, 140, 141, 227, NEW_ITEM + ITEM_MILK_P }, { ITEM_CHEESE_X, 142, 143, 144, 228, NEW_ITEM + ITEM_CHEESE_P } };
int recipe_on(int r) { return r ? g_cfg.bestgoods : g_cfg.bigmine; }      /* (the first is the mines': Elli Leaves) */
int new_item_cooked(CPU *c) {
    for (int r = 0; r < NEW_RECIPES; r++) {
        if (!recipe_on(r)) continue;
        int found = 0, all = 0, n = 0, place = -1, room = 0;
        for (int k = 1; k < 6; k++) if (new_recipes[r][k]) all |= 1 << k;
        for (uint32_t i = 0; i < 8; i++) {
            uint32_t id = MEM_R16(INGREDIENTS + i * 2);
            if (!id) continue;
            n++;
            for (int k = 1; k < 6; k++) if (id == new_recipes[r][k]) found |= 1 << k;
        }
        if (n != (r ? 5 : 4) || found != all) continue;
        uint32_t made = NEW_ITEM + new_recipes[r][0];
        for (int i = 0; i < 80; i++) {
            uint32_t known = MEM_R16(RECIPES + (uint32_t)i * 22);
            if (known == made) place = i;
            if (!known) room = 1;
        }
        MEM_W16(c->r[4], (uint16_t)made);
        MEM_W16(c->r[5], 0);
        c->r[2] = place >= 0 ? (uint32_t)place : room ? 255u : 254u;
        return 1;
    }
    for (uint32_t i = 0; i < 8; i++) MEM_W16(INGREDIENTS + i * 2, (uint16_t)product_like(MEM_R16(INGREDIENTS + i * 2)));
    return 0;
}

/* The title's logo, one picture of 256 by 136, sent row by row (8003CBA8: a0 the place in the video memory,
 * halfwords x, y, w, h; a1 the pixels): its last line, "Back to Nature", becomes the mod's. */
#include "title_logo.h"
void title_logo(CPU *c) {
    uint32_t r = c->r[4], from = c->r[5], sum = 0;
    if (MEM_R16(r) != 576 || MEM_R16(r + 4) != 128 || MEM_R16(r + 6) != 1) return;
    uint32_t row = MEM_R16(r + 2) - 256u;
    if (row - TITLE_ROW >= sizeof TITLE_SUMS / sizeof *TITLE_SUMS) return;
    for (uint32_t k = 0; k < 256; k++) sum = sum * 31 + MEM_R8(from + k);
    if (sum != TITLE_SUMS[row - TITLE_ROW]) return;             /* another picture */
    for (uint32_t i = 0; TITLE_RUNS[i] != 255; i += 3u + TITLE_RUNS[i + 2]) {
        if (TITLE_RUNS[i] != row) continue;
        for (uint32_t k = 0; k < TITLE_RUNS[i + 2]; k++) MEM_W8(from + TITLE_RUNS[i + 1] + k, TITLE_RUNS[i + 3 + k]);
    }
}
