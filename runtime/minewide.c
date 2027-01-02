/* Wider floors for the mines (minewide): the game's rooms are 10 x 10 squares of 400 with a strip of ground, a wall
 * of rock at the left and the back and a drop at the right and the front. All of it is cut at every 400, so a wider
 * room is the same one with columns and rows put in: some of its own, mirrored and then as they are, which join
 * without a seam. The model (a table of parts, each a cell of 1600; their points; polygons; corners) is made anew
 * behind the area's own, where only bigger areas have theirs (the farm's goes to 801AC000), and the area's pointers
 * are set to it: what draws, what is walked on and what is in the way all go by them. */
#include "psx.h"
#include "psx_recomp.h"
#include <string.h>

#define AREA_MODEL 0x80128818u      /* the area's model, its parts' points */
#define TILES 0x8009E5F8u
#define OURS 0x80190000u            /* the model made here */
#define OURS_END 0x801A8000u
#define STATE MINE_WIDE             /* mark, w, h; then 400 bytes of what is on the squares and 400 of what was dug */
#define MARK 0x45444957u
#define MOST_POLYS 2400
#define MOST_CORNERS 2400
#define PARTS 200

typedef struct { uint32_t head, tex[4]; uint8_t col[4][4]; int16_t at[4][3]; uint8_t n, cols; int8_t c, r; } Poly;
static Poly from[512];
static int froms;
static const struct { uint16_t kind, size; uint8_t at, n, cols, tex; } KINDS[8] = {
    { 0x2101, 16, 8, 3, 1, 0 }, { 0x3101, 24, 16, 3, 3, 0 }, { 0x2501, 28, 20, 3, 1, 1 }, { 0x3501, 36, 28, 3, 3, 1 },
    { 0x2901, 16, 8, 4, 1, 0 }, { 0x3901, 28, 20, 4, 4, 0 }, { 0x2D01, 32, 24, 4, 1, 1 }, { 0x3D01, 44, 36, 4, 4, 1 } };
static int kind_of(uint32_t head) { for (int i = 0; i < 8; i++) if (KINDS[i].kind == (head >> 16 & 0xFDFFu)) return i; return -1; }

/* the column of 400 all of it is in: -1 left of the squares, 10 right of them; -2 none */
static int strip(int lo, int hi) {
    if (hi <= 0) return -1;
    if (lo >= 4000) return 10;
    int s = lo / 400;
    return lo < 0 || hi > (s + 1) * 400 ? -2 : s;
}
static int read_model(uint32_t model) {
    uint32_t table = model + 12;
    int parts = (int)MEM_R32(model + 8);
    froms = 0;
    if (parts <= 0 || parts > 100) return 0;
    for (int i = 0; i < parts; i++) {
        uint32_t part = table + 28u * (uint32_t)i, corners = table + MEM_R32(part), p = table + MEM_R32(part + 16);
        for (int k = (int)MEM_R32(part + 20); k > 0; k--) {
            int t = kind_of(MEM_R32(p));
            if (t < 0 || froms == 512 || p >= OURS) return 0;
            Poly *q = &from[froms++];
            memset(q, 0, sizeof *q);
            q->head = MEM_R32(p); q->n = KINDS[t].n; q->cols = KINDS[t].cols;
            uint32_t at = p + 4;
            if (KINDS[t].tex) for (int j = 0; j < q->n; j++, at += 4) q->tex[j] = MEM_R32(at);
            for (int j = 0; j < q->cols; j++, at += 4) for (int a = 0; a < 4; a++) q->col[j][a] = MEM_R8(at + (uint32_t)a);
            int x0 = 9999, x1 = -9999, z0 = 9999, z1 = -9999;
            for (int j = 0; j < q->n; j++) {
                uint32_t v = corners + 8u * MEM_R16(p + KINDS[t].at + 2u * (uint32_t)j);
                for (int a = 0; a < 3; a++) q->at[j][a] = (int16_t)MEM_R16(v + 2u * (uint32_t)a);
                int x = q->at[j][0] + 2000, z = 2000 - q->at[j][2];
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (z < z0) z0 = z;
                if (z > z1) z1 = z;
            }
            q->c = (int8_t)strip(x0, x1);
            q->r = (int8_t)strip(z0, z1);
            if (q->c == -2 || q->r == -2) return 0;
            p += KINDS[t].size;
        }
    }
    return froms > 0;
}

/* the room's own strip that comes to the place T of N, and whether mirrored */
static int source(int t, int n, int *mirror) {
    int more = (n - 10) / 2;
    *mirror = 0;
    if (t < 8) return t;
    if (t < 8 + more) { *mirror = 1; return 15 - t; }
    return t - 2 * more;
}
static int moved(int v, int s, int t, int mirror) {        /* along one way, 0 at the squares' edge */
    if (s < 0) return v;
    v -= s * 400;
    return t * 400 + (mirror ? 400 - v : v);
}

static int16_t corner[MOST_CORNERS][3];
static uint16_t slot[8192];
static int corners;
static int corner_of(int x, int y, int z) {
    uint32_t k = ((uint32_t)(x * 73 + y * 1201 + z * 9973) * 2654435761u) >> 19;
    for (;; k = (k + 1) & 8191) {
        int i = slot[k] - 1;
        if (i < 0) break;
        if (corner[i][0] == x && corner[i][1] == y && corner[i][2] == z) return i;
    }
    if (corners == MOST_CORNERS) return -1;
    corner[corners][0] = (int16_t)x; corner[corners][1] = (int16_t)y; corner[corners][2] = (int16_t)z;
    slot[k] = (uint16_t)++corners;
    return corners - 1;
}

static Poly to[MOST_POLYS];
static int16_t part_of[MOST_POLYS], part_at[PARTS][3];
static int down(int v) { return (v >= 0 ? v / 1600 : -((1599 - v) / 1600)) * 1600 + 800; }

static int make(int w, int h) {
    int tos = 0, parts = 0;
    for (int r = -1; r <= h; r++) for (int c = -1; c <= w; c++) {
        int mx, mz, sc = source(c, w, &mx), sr = source(r, h, &mz);
        for (int i = 0; i < froms; i++) {
            const Poly *f = &from[i];
            if (f->c != sc || f->r != sr) continue;
            if (tos == MOST_POLYS) return 0;
            Poly *q = &to[tos];
            *q = *f;
            int mid[3] = { 0, 0, 0 };
            for (int j = 0; j < f->n; j++) {
                int x = f->at[j][0] + 2000, z = 2000 - f->at[j][2];
                if (f->head & 8) {                  /* (one to dig in: its picture is set by the order of its corners: only the light is mirrored) */
                    for (int k = 0; f->cols > 1 && k < f->n; k++)
                        if (f->at[k][0] + 2000 == (mx ? sc * 800 + 400 - x : x) && 2000 - f->at[k][2] == (mz ? sr * 800 + 400 - z : z)) memcpy(q->col[j], f->col[k], 4);
                    x = moved(x, sc, c, 0); z = moved(z, sr, r, 0);
                } else { x = moved(x, sc, c, mx); z = moved(z, sr, r, mz); }
                q->at[j][0] = (int16_t)(x - 2000); q->at[j][2] = (int16_t)(2000 - z);
                for (int a = 0; a < 3; a++) mid[a] += q->at[j][a];
            }
            if (!(f->head & 8) && mx != mz) {       /* (seen from its other side otherwise) */
                Poly o = *q;
                static const uint8_t TURN[4] = { 1, 0, 3, 2 };
                for (int j = 0; j < f->n; j++) {
                    int k = f->n == 3 && j == 2 ? 2 : TURN[j];
                    memcpy(q->at[j], o.at[k], 6);
                    if (f->cols > 1) memcpy(q->col[j], o.col[k], 4);
                    q->tex[j] = (o.tex[j] & 0xFFFF0000u) | (o.tex[k] & 0xFFFFu);
                }
            }
            int p = 0;
            for (int a = 0; a < 3; a++) mid[a] = down(mid[a] / f->n);
            while (p < parts && (part_at[p][0] != mid[0] || part_at[p][1] != mid[1] || part_at[p][2] != mid[2])) p++;
            if (p == parts) {
                if (parts == PARTS) return 0;
                for (int a = 0; a < 3; a++) part_at[p][a] = (int16_t)mid[a];
                parts++;
            }
            part_of[tos++] = (int16_t)p;
        }
    }
    corners = 0;
    memset(slot, 0, sizeof slot);
    uint32_t was = MEM_R32(AREA_MODEL), points = MEM_R32(AREA_MODEL + 4), table = OURS + 12, at = table + 28u * (uint32_t)parts + 4 + 8u * (uint32_t)parts;
    MEM_W32(OURS, MEM_R32(was)); MEM_W32(OURS + 4, MEM_R32(was + 4)); MEM_W32(OURS + 8, (uint32_t)parts);
    for (int p = 0; p < parts; p++) {
        uint32_t part = table + 28u * (uint32_t)p;
        int n = 0;
        MEM_W32(part + 16, at - table);
        for (int i = 0, t = 0; t < 8; i++) {        /* (kind after kind: the game draws them in that order, once) */
            if (i == tos) { i = -1; t++; continue; }
            const Poly *q = &to[i];
            if (part_of[i] != p || kind_of(q->head) != t) continue;
            if (at + 64 > OURS_END) return 0;
            uint32_t a = at;
            MEM_W32(a, q->head); a += 4;
            if (KINDS[t].tex) for (int j = 0; j < q->n; j++, a += 4) MEM_W32(a, q->tex[j]);
            for (int j = 0; j < q->cols; j++, a += 4) for (int b = 0; b < 4; b++) MEM_W8(a + (uint32_t)b, q->col[j][b]);
            MEM_W16(at + KINDS[t].size - 2, 0);
            for (int j = 0; j < q->n; j++) {
                int v = corner_of(q->at[j][0], q->at[j][1], q->at[j][2]);
                if (v < 0) return 0;
                MEM_W16(at + KINDS[t].at + 2u * (uint32_t)j, (uint32_t)v);
            }
            if (q->head & 8) {
                int x = 9999, z = -9999;
                for (int j = 0; j < q->n; j++) { if (q->at[j][0] < x) x = q->at[j][0]; if (q->at[j][2] > z) z = q->at[j][2]; }
                MEM_W32(TILES + (uint32_t)((2000 - z) / 400 * 45 + (x + 2000) / 400) * 4, at);
            }
            at += KINDS[t].size;
            n++;
        }
        MEM_W32(part + 20, (uint32_t)n);
    }
    if (at + 8u * (uint32_t)corners > OURS_END) return 0;
    for (int i = 0; i < corners; i++) { for (uint32_t a = 0; a < 3; a++) MEM_W16(at + 8u * (uint32_t)i + 2 * a, (uint16_t)corner[i][a]); MEM_W16(at + 8u * (uint32_t)i + 6, 0); }
    uint32_t ours = table + 28u * (uint32_t)parts;
    MEM_W32(ours, MEM_R32(points));
    for (int p = 0; p < parts; p++) {
        uint32_t part = table + 28u * (uint32_t)p;
        MEM_W32(part, at - table); MEM_W32(part + 4, (uint32_t)corners);
        MEM_W32(part + 8, at - table); MEM_W32(part + 12, 0); MEM_W32(part + 24, MEM_R32(was + 12 + 24));
        for (uint32_t a = 0; a < 3; a++) MEM_W16(ours + 4 + 8u * (uint32_t)p + 2 * a, (uint16_t)part_at[p][a]);
        MEM_W16(ours + 4 + 8u * (uint32_t)p + 6, 0);
    }
    MEM_W32(AREA_MODEL, OURS);
    MEM_W32(AREA_MODEL + 4, ours);
    LOGI("mine: a floor of %d x %d: %d polygons, %d corners, %d parts, to %x", w, h, tos, corners, parts, at + 8u * (uint32_t)corners);
    return 1;
}

/* the area has come and its squares are known: W x H of them (10 to 20, even), for the floor marked KEY; 0 = it stays as it is */
int mine_widen(int w, int h, int key) {
    int again = MEM_R32(AREA_MODEL) == OURS;        /* (not read anew) */
    if (!again) MEM_W32(STATE, 0);
    if (w == 10 && h == 10) return 0;
    if (again && MEM_R32(STATE) == MARK && MEM_R16(STATE + 8) == (uint32_t)key) return 1;
    if (again || MEM_R32(AREA_MODEL) >= OURS - 0x8000u || !read_model(MEM_R32(AREA_MODEL))) { LOGE("mine: this floor cannot be wider"); return 0; }
    uint32_t tiles[100];
    for (uint32_t i = 0; i < 100; i++) tiles[i] = MEM_R32(TILES + (i / 10 * 45 + i % 10) * 4);
    if (!make(w, h)) {
        LOGE("mine: no room for a wider floor");
        for (uint32_t i = 0; i < 100; i++) MEM_W32(TILES + (i / 10 * 45 + i % 10) * 4, tiles[i]);
        return 0;
    }
    MEM_W32(STATE, MARK);
    MEM_W16(STATE + 4, (uint32_t)w);
    MEM_W16(STATE + 6, (uint32_t)h);
    MEM_W16(STATE + 8, (uint32_t)key);
    for (uint32_t i = 0; i < 800; i += 4) MEM_W32(STATE + 16 + i, 0);
    return 1;
}
int mine_is_wide(int key) { return MEM_R32(STATE) == MARK && MEM_R16(STATE + 8) == (uint32_t)key && MEM_R32(AREA_MODEL) == OURS; }
