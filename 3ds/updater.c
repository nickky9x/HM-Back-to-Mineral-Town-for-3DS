/* updater.c: see updater.h.
 *
 * The game can't be downloaded: the .3dsx and the .cia have its translated code, so each player's is built on his computer
 * from his disc. What is asked of GitHub is a text with the newest version's number and what is new in it (builder/latest.txt).
 *
 * The Builder finds the console by a broadcast on UDP port PORT ("BTMT?", answered "BTMT1 cia 1.1") and connects to the
 * same port of TCP. It sends 64 bytes: "BTMTUPD1", the code shown on the console, "cia" or "3dsx" (8 bytes each), the size
 * (4 bytes, little-endian), 4 empty ones, the SHA-256; is answered Y (or N, another code or kind; five of these end it), sends the
 * file and is answered D (done), S (the SHA-256 is another), W (could not be written) or I (could not be installed: the .cia
 * is in /cias, for FBI). Nothing listens but while the player waits for it on that page. */
#ifndef UP_TEST
#include "port.h"
#include <malloc.h>
#else
#include "up_test.h"            /* the same on a computer, for a test */
#endif
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include "updater.h"
#include "updater_system.h"
void ui_changed(void);
#include "version.h"

#define PORT 17496
#define LATEST "https://raw.githubusercontent.com/nickky9x/HM-Back-to-Mineral-Town-for-3DS/3ds/builder/latest.txt"
#define PIECE 0x8000
#define PART DATA_DIR "update.part"
#define MOST (64u << 20)

Update up;
static volatile bool stop, busy;            /* the page was closed; the thread runs */
static volatile int job;                    /* one number a page opened or a button pressed: an old answer is not for it */

static void state(int s) { up.state = s; ui_changed(); }
static void fail(int why) { up.error = why; state(UP_FAILED); }

/* ------------------------------------------------------------------ SHA-256 (FIPS 180-4) */
typedef struct { uint32_t h[8]; uint64_t n; uint8_t b[64]; } Sha;
static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
static void sha_block(Sha *s, const uint8_t *p) {
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++)
        w[i] = w[i - 16] + (ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(v, s->h, sizeof v);
    for (int i = 0; i < 64; i++) {
        uint32_t a = v[7] + (ROR(v[4], 6) ^ ROR(v[4], 11) ^ ROR(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
        uint32_t b = (ROR(v[0], 2) ^ ROR(v[0], 13) ^ ROR(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        memmove(v + 1, v, 7 * sizeof *v);
        v[4] += a;
        v[0] = a + b;
    }
    for (int i = 0; i < 8; i++) s->h[i] += v[i];
}
static void sha_begin(Sha *s) {
    static const uint32_t first[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    memcpy(s->h, first, sizeof first);
    s->n = 0;
}
static void sha_add(Sha *s, const uint8_t *p, size_t n) {
    while (n) {
        size_t at = s->n & 63, k = 64 - at < n ? 64 - at : n;
        memcpy(s->b + at, p, k);
        s->n += k; p += k; n -= k;
        if (!(s->n & 63)) sha_block(s, s->b);
    }
}
static void sha_end(Sha *s, uint8_t out[32]) {
    uint64_t bits = s->n * 8;
    uint8_t one = 0x80, zero = 0, len[8];
    sha_add(s, &one, 1);
    while ((s->n & 63) != 56) sha_add(s, &zero, 1);
    for (int i = 0; i < 8; i++) len[i] = (uint8_t)(bits >> (56 - i * 8));
    sha_add(s, len, 8);
    for (int i = 0; i < 32; i++) out[i] = (uint8_t)(s->h[i / 4] >> (24 - i % 4 * 8));
}

/* ------------------------------------------------------------------ the newest version */
/* 1.10 is after 1.9 */
static int later(const char *a, const char *b) {
    while (*a || *b) {
        char *ea, *eb;
        long x = strtol(a, &ea, 10), y = strtol(b, &eb, 10);
        if (x != y) return x > y ? 1 : -1;
        if (ea == a && eb == b) return 0;
        a = *ea == '.' ? ea + 1 : ea;
        b = *eb == '.' ? eb + 1 : eb;
        if (ea[0] && ea[0] != '.' && eb[0] && eb[0] != '.') return 0;
    }
    return 0;
}

/* the first line the number, then what is new, a line each */
static int understand(char *t) {
    int line = -1;
    memset(up.notes, 0, sizeof up.notes);
    for (char *p = strtok(t, "\r\n"); p && line < 4; p = strtok(NULL, "\r\n"), line++) {
        for (char *q = p; *q; q++) if ((uint8_t)*q < 32 || (uint8_t)*q > 126) *q = ' ';
        if (line < 0) {
            if (*p < '0' || *p > '9' || strlen(p) >= sizeof up.version) return -1;
            strcpy(up.version, p);
        } else snprintf(up.notes[line], sizeof up.notes[line], "%s", p);
    }
    return line < 0 ? -1 : later(up.version, MOD_VERSION) > 0;
}

static void check_main(void *arg) {
    int mine = (int)(intptr_t)arg, answer = -1;
    char text[1024];
    if (up_fetch(LATEST, text, sizeof text)) answer = understand(text);
    busy = false;
    if (mine != job) return;
    up.newer = answer;
    state(UP_ANSWER);
}

/* ------------------------------------------------------------------ from the Builder */
static bool wait_for(int fd, short what, int ms) {
    for (; ms > 0 && !stop; ms -= 100) {
        struct pollfd p = { .fd = fd, .events = what };
        int n = poll(&p, 1, 100);
        if (n < 0) return false;
        if (n > 0) return true;
    }
    return false;
}
static bool take(int fd, void *to, size_t n) {
    for (uint8_t *p = to; n;) {
        if (!wait_for(fd, POLLIN, 15000)) return false;
        ssize_t k = recv(fd, p, n, 0);
        if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) continue;
        if (k <= 0) return false;
        p += k;
        n -= (size_t)k;
    }
    return true;
}
static void answer(int fd, char c) { send(fd, &c, 1, 0); }

/* the new game in the place of the old, whole or not at all */
static int put_3dsx(void) {
    static const char *const now = DATA_DIR "hmbtn.3dsx", *const old = DATA_DIR "hmbtn.3dsx.old";
    unlink(old);
    rename(now, old);
    if (!rename(PART, now)) { unlink(old); return 0; }
    rename(old, now);
    return UPE_WRITE;
}
static int put_cia(uint8_t *piece, uint32_t size) {
    if (up_install_cia(PART, piece, PIECE, size)) { unlink(PART); return 0; }
    mkdir(SD_ROOT "cias", 0777);
    unlink(SD_ROOT "cias/hmbtn.cia");
    rename(PART, SD_ROOT "cias/hmbtn.cia");
    return UPE_INSTALL;
}

/* one connection. -1: refused, or it broke before anything was written: go on waiting */
static int serve(int fd, uint8_t *piece) {
    uint8_t head[64], sum[32];
    char kind[8] = "", code[8] = "";
    if (!take(fd, head, sizeof head) || memcmp(head, "BTMTUPD1", 8)) return -1;
    memcpy(code, head + 8, 7);
    memcpy(kind, head + 16, 7);
    uint32_t size = head[24] | head[25] << 8 | head[26] << 16 | (uint32_t)head[27] << 24;
    if (strcmp(code, up.code) || strcmp(kind, up_kind()) || size < 0x1000 || size > MOST) { answer(fd, 'N'); return -1; }
    FILE *f = fopen(PART, "wb");
    if (!f) { answer(fd, 'W'); return UPE_WRITE; }
    answer(fd, 'Y');
    up.percent = 0;
    state(UP_RECEIVING);
    Sha s;
    sha_begin(&s);
    int bad = 0;
    for (uint32_t at = 0; at < size && !bad;) {
        size_t n = size - at < PIECE ? size - at : PIECE;
        if (!take(fd, piece, n)) bad = UPE_LOST;
        else if (fwrite(piece, 1, n, f) != n) bad = UPE_WRITE;
        else {
            sha_add(&s, piece, n);
            at += n;
            int k = (int)((uint64_t)at * 100 / size);
            if (k != up.percent) { up.percent = k; ui_changed(); }
        }
    }
    if (fclose(f) && !bad) bad = UPE_WRITE;
    sha_end(&s, sum);
    if (!bad && memcmp(sum, head + 32, 32)) bad = UPE_SHA;
    if (bad) unlink(PART);
    else {
        state(UP_INSTALLING);
        bad = !strcmp(kind, "cia") ? put_cia(piece, size) : put_3dsx();
    }
    answer(fd, !bad ? 'D' : bad == UPE_SHA ? 'S' : bad == UPE_INSTALL ? 'I' : 'W');
    svcSleepThread(200000000);                      /* (it leaves before the connection closes) */
    return bad;
}

static int listen_at(int type) {
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORT) };
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    int fd = socket(AF_INET, type, 0), on = 1;
    if (fd < 0) return -1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) || (type == SOCK_STREAM && listen(fd, 1))) { close(fd); return -1; }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    return fd;
}

static void receive_main(void *arg) {
    (void)arg;
    int bad = UPE_WIFI, door = -1, call = -1, wrong = 0;
    uint8_t *piece = malloc(PIECE);
    uint32_t ip = piece ? up_net_start() : 0;
    if (!piece) bad = UPE_MEMORY;
    else if (ip && ip != 0xFFFFFFFFu && (door = listen_at(SOCK_STREAM)) >= 0) {
        call = listen_at(SOCK_DGRAM);               /* (without it the address can be typed) */
        snprintf(up.address, sizeof up.address, "%s", inet_ntoa((struct in_addr){ ip }));
        state(UP_WAITING);
        up_stay_awake(true);
        bad = -1;
        while (!stop && bad < 0 && wrong < 5) {
            struct pollfd p[2] = { { .fd = door, .events = POLLIN }, { .fd = call, .events = POLLIN } };
            if (poll(p, call < 0 ? 1 : 2, 200) <= 0) continue;
            struct sockaddr_in who;
            socklen_t n = sizeof who;
            if (call >= 0 && p[1].revents & POLLIN) {
                char t[32];
                ssize_t k = recvfrom(call, t, sizeof t, 0, (struct sockaddr *)&who, &n);
                if (k == 5 && !memcmp(t, "BTMT?", 5)) {
                    int l = snprintf(t, sizeof t, "BTMT1 %s " MOD_VERSION, up_kind());
                    sendto(call, t, (size_t)l, 0, (struct sockaddr *)&who, n);
                }
            }
            if (!(p[0].revents & POLLIN)) continue;
            n = sizeof who;
            int fd = accept(door, (struct sockaddr *)&who, &n);
            if (fd < 0) continue;
            bad = serve(fd, piece);
            close(fd);
            if (bad < 0) wrong++;
        }
        up_stay_awake(false);
        if (bad < 0) bad = UPE_CODE;
    }
    if (door >= 0) close(door);
    if (call >= 0) close(call);
    up_net_end();
    free(piece);
    bool closed = stop;
    busy = false;
    if (closed) return;
    if (bad) fail(bad);
    else state(UP_DONE);
}

/* ------------------------------------------------------------------ the page's buttons (the game's thread) */
static bool run(void (*what)(void *), int arg) {
    if (busy) return false;
    busy = true;
    stop = false;
    if (up_thread(what, (void *)(intptr_t)arg)) return true;
    busy = false;
    return false;
}
void up_open(void) {
    if (up.state != UP_CLOSED) return;
    up.newer = -1;
    up.error = 0;
    job++;
    state(UP_CHECKING);
    if (!run(check_main, job)) state(UP_ANSWER);    /* (the one before still ends) */
}
void up_receive(void) {
    if (up.state != UP_ANSWER && up.state != UP_FAILED) return;
    snprintf(up.code, sizeof up.code, "%04u", (unsigned)(up_random() % 10000));
    up.address[0] = 0;
    state(UP_WAITING);
    if (!run(receive_main, 0)) fail(UPE_MEMORY);
}
bool up_close(void) {
    if (up.state == UP_RECEIVING || up.state == UP_INSTALLING) return false;
    stop = true;
    job++;
    state(UP_CLOSED);
    return true;
}
