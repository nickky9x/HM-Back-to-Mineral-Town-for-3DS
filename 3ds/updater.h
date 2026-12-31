/* A new version, without taking the SD card out (updater.c): asks GitHub which is the newest, and takes the game from the
 * Builder on the computer (builder/builder.pyw), over the Wi-Fi of the house. The bottom screen draws it (ui.c). */
#pragma once
enum { UP_CLOSED, UP_CHECKING, UP_ANSWER, UP_WAITING, UP_RECEIVING, UP_INSTALLING, UP_DONE, UP_FAILED };
enum { UPE_NONE, UPE_WIFI, UPE_MEMORY, UPE_LOST, UPE_SHA, UPE_WRITE, UPE_INSTALL, UPE_CODE };      /* what failed */
typedef struct {
    volatile int state, error, percent;
    volatile int newer;                     /* the answer: 1 there is a newer one, 0 this is it, -1 no answer */
    char version[16], notes[4][48];         /* of the newest */
    char code[8], address[24];              /* waiting for the Builder */
} Update;
extern Update up;
void up_open(void);                         /* asks at once */
void up_receive(void);
bool up_close(void);                        /* false: not now, it is being written */
