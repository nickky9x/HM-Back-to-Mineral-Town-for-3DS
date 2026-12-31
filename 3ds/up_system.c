/* up_system.c: what updater.c asks of the console. */
#include "port.h"
#include <malloc.h>
#include <string.h>
#include "updater_system.h"

const char *up_kind(void) { return envIsHomebrew() ? "3dsx" : "cia"; }         /* from the Homebrew Launcher, or a title */
unsigned up_random(void) { return (unsigned)(svcGetSystemTick() * 2654435761u >> 12); }
bool up_thread(void (*what)(void *), void *arg) { return threadCreate(what, arg, 32 * 1024, 0x39, 0, true) != NULL; }
void up_stay_awake(bool on) { aptSetSleepAllowed(!on); }

/* a small text; what it says is only shown, so whose the certificate is does not matter (the console's own list is old) */
bool up_fetch(const char *url, char *to, u32 room) {
    httpcContext h;
    u32 status = 0, got = 0;
    bool good = false;
    if (R_FAILED(httpcInit(0))) return false;
    if (R_SUCCEEDED(httpcOpenContext(&h, HTTPC_METHOD_GET, url, 1))) {
        httpcSetSSLOpt(&h, SSLCOPT_DisableVerify);
        httpcSetKeepAlive(&h, HTTPC_KEEPALIVE_DISABLED);
        httpcAddRequestHeaderField(&h, "User-Agent", "HM-Back-to-Mineral-Town");
        httpcAddRequestHeaderField(&h, "Connection", "close");
        Result r = httpcBeginRequest(&h), s = 0;
        if (R_SUCCEEDED(r)) s = httpcGetResponseStatusCodeTimeout(&h, &status, 12000000000ull);
        if (R_SUCCEEDED(r) && R_SUCCEEDED(s) && status == 200) {
            Result e = httpcDownloadData(&h, (u8 *)to, room - 1, &got);
            good = got && (R_SUCCEEDED(e) || e == (Result)HTTPC_RESULTCODE_DOWNLOADPENDING);
            to[got < room ? got : room - 1] = 0;
        }
        LOGI("update: asked GitHub: %08lX %08lX, status %lu, %lu bytes", (unsigned long)r, (unsigned long)s, (unsigned long)status, (unsigned long)got);
        httpcCloseContext(&h);
    }
    httpcExit();
    return good;
}

static u32 *room;
u32 up_net_start(void) {
    if (!(room = memalign(0x1000, 0x100000))) return 0;
    Result r = socInit(room, 0x100000);
    if (R_FAILED(r)) { LOGW("update: no network: %08lX", (unsigned long)r); free(room); room = NULL; return 0; }
    return (u32)gethostid();
}
void up_net_end(void) {
    if (!room) return;
    socExit();
    free(room);
    room = NULL;
}

/* the title over the one that runs, as FBI does with itself: the new one is there from the next start on */
bool up_install_cia(const char *path, u8 *piece, u32 most, u32 size) {
    Handle h;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    Result r = amInit();
    if (R_FAILED(r)) { LOGW("update: am %08lX", (unsigned long)r); fclose(f); return false; }
    r = AM_StartCiaInstall(MEDIATYPE_SD, &h);
    if (R_SUCCEEDED(r)) {
        for (u32 at = 0; at < size && R_SUCCEEDED(r);) {
            u32 n = (u32)fread(piece, 1, size - at < most ? size - at : most, f), put = 0;
            if (!n) { r = -1; break; }
            r = FSFILE_Write(h, &put, at, piece, n, 0);
            if (R_SUCCEEDED(r) && put != n) r = -1;
            at += n;
        }
        if (R_SUCCEEDED(r)) r = AM_FinishCiaInstall(h);
        else AM_CancelCIAInstall(h);
    }
    LOGI("update: installed: %08lX", (unsigned long)r);
    amExit();
    fclose(f);
    return R_SUCCEEDED(r);
}
