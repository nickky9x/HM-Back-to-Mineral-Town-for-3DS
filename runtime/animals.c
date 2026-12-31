/* The care of the animals, as in Friends of Mineral Town: the brushing (animalcare) and the old age (oldage).
 *
 * The night of an animal (800DEB00 a cow's, 800E06E0 a sheep's, 800E21E4 a chicken's) adds to its affection (+22)
 * for the talk (its flag 0x2) and the food (0x1), and just clears the flag of the brush (0x4): brushing it showed
 * the hearts and did nothing. With animalcare it gives BRUSHED more.
 *
 * Old age: an animal from some age on (+26, in years) gets the flags 0x100 (dead) and 0x80000 (of age) by a roll,
 * in its last year always. The event of the morning asks for one dead of age (800CFAD0) by comparing the flag,
 * 0x80000, with 1: never so, and it stays there as it was, neither ill nor older, for good. With oldage the event
 * sees it, the ages are those of LIVES and the roll is ODDS in 100 a night from then on. The ones an old card has
 * with these flags are given their lives back first. */
#include "psx.h"
#include "psx_recomp.h"

#define HERD 0x800749F4u
#define HERD_SIZE 184u
#define HERD_N 20u
#define HENS 0x800742ECu
#define HEN_SIZE 180u
#define HENS_N 10u
#define HEARTS 22u
#define AGE 26u
#define FLAGS 52u
#define IS_BRUSHED 0x4u
#define DEAD 0x100u
#define OF_AGE 0x80000u
#define RANDOM 0x80012A34u
#define BRUSHED 2
#define HEN_LIFE 3
#define HERD_LIFE 5
#define ODDS 5

static int is_hen(uint32_t a) { return a >= HENS && a < HENS + HENS_N * HEN_SIZE; }

/* a cow's or a sheep's night, the food just counted (800DEC2C / 800E0848; s0 it): its +22 is kept in 0..255 after */
void animal_brushed(uint32_t a) {
    if (g_cfg.animalcare && (MEM_R32(a + FLAGS) & IS_BRUSHED)) MEM_W16(a + HEARTS, (uint16_t)(MEM_R16(a + HEARTS) + BRUSHED));
}

/* its age, as the game's rolls of old age read it (it is not dead): 0 for them, and the roll is here */
uint32_t animal_age(CPU *c, uint32_t a, uint32_t age, int last) {
    if (!g_cfg.oldage) return age;
    if (last && (int16_t)age >= (is_hen(a) ? HEN_LIFE : HERD_LIFE) && between_call(c, RANDOM, 100, 0) < ODDS)
        MEM_W32(a + FLAGS, MEM_R32(a + FLAGS) | DEAD | OF_AGE);
    return 0;
}

/* the event's question (800CFAE0: v1 the flag 0x80000 of one, a1 which it asks for): 1 if it is set */
uint32_t animal_of_age(uint32_t flag) { return g_cfg.oldage ? flag != 0 : flag; }

/* the night begins (800CECB0): whoever still has the flags of age was not seen by the event of its morning */
void animals_night(void) {
    if (!g_cfg.oldage) return;
    for (uint32_t i = 0; i < HERD_N + HENS_N; i++) {
        uint32_t a = i < HERD_N ? HERD + i * HERD_SIZE : HENS + (i - HERD_N) * HEN_SIZE, f = MEM_R32(a + FLAGS);
        if (MEM_R16(a) && (f & OF_AGE)) MEM_W32(a + FLAGS, f & ~(OF_AGE | DEAD));
    }
}
