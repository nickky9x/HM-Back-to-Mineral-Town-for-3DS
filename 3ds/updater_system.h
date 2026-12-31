/* What updater.c asks of the system it runs on: up_system.c on the console. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifndef SD_ROOT
#define SD_ROOT "sdmc:/"
#endif
const char *up_kind(void);                          /* "cia" or "3dsx": as this one was started */
unsigned up_random(void);
bool up_thread(void (*what)(void *), void *arg);
void up_stay_awake(bool on);
bool up_fetch(const char *url, char *to, uint32_t room);
uint32_t up_net_start(void);                        /* the address, 0 no network */
void up_net_end(void);
bool up_install_cia(const char *path, uint8_t *piece, uint32_t most, uint32_t size);
