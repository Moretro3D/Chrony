#pragma GCC optimize("O3")
#include "accueil.h"
#include <math.h>
#include <string.h>
extern "C" const uint16_t logo_px[]; extern "C" const uint8_t tache_a[], tache_l[], halo[]; extern "C" const int16_t tirs[][5]; extern "C" const int nb_tirs;
static const int W = 1024, H = 600, LW = 468, LH = 520, LX = (W - LW) / 2, LY = 28, N = 72, C = 16, CW = W / C, CH = (H + C - 1) / C, MAXT = 320;
// Durees en ms : vol, eclatement, peinture pure, passage au logo, gouttes
static const int VOL = 230, ETALE = 90, ATTEND = 110, FOND = 260, GOUTTE = 420, VIE = ATTEND + FOND, NG = 4;
static const int ALLUME = 520, REFLET = 620, TENUE = 500;

static inline uint32_t et(uint32_t c) { return (c | c << 16) & 0x07E0F81F; }
static inline uint16_t rt(uint32_t c) { c &= 0x07E0F81F; return c | c >> 16; }
static inline uint16_t mel(uint16_t a, uint16_t b, int k) { uint32_t x = et(a), y = et(b); return rt(x + (((y - x) * k) >> 5)); }   // k de 0 a 32
static inline uint16_t logo(int x, int y) { x -= LX; y -= LY; return x >= 0 && y >= 0 && x < LW && y < LH ? logo_px[y * LW + x] : 0; }
static inline uint32_t hasard(uint32_t s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s * 2654435761u; }
static float alea(uint32_t s, int k) { return (hasard(s * 7919 + k * 104729 + 1) >> 8) / 16777216.0f; }

struct Tache { int16_t x, y, r; uint8_t k, m, blanc; uint16_t c; };
struct Trait { float x0, y0, dx, dy, i2, w; uint16_t c; };             // trainee effilee, de la queue vers la bille
struct Point { float x, y, r; uint8_t a; uint16_t c; };              // petite bille adoucie, opacite a de 0 a 32
static uint8_t sale[CW * CH];
static void marque(int x0, int y0, int x1, int y1) {
  if (x1 < 0 || y1 < 0 || x0 >= W || y0 >= H) return;
  x0 = x0 < 0 ? 0 : x0 / C; y0 = y0 < 0 ? 0 : y0 / C; x1 = x1 >= W ? CW - 1 : x1 / C; y1 = y1 >= H ? CH - 1 : y1 / C;
  for (int j = y0; j <= y1; j++) for (int i = x0; i <= x1; i++) sale[j * CW + i] |= 1;
}
static void tache(const Tache &o, uint16_t *b, int cx, int cy) {
  int x0 = o.x - o.r > cx ? o.x - o.r : cx, x1 = o.x + o.r < cx + C ? o.x + o.r : cx + C, y0 = o.y - o.r > cy ? o.y - o.r : cy, y1 = o.y + o.r < cy + C ? o.y + o.r : cy + C;
  if (x0 >= x1 || y0 >= y1) return;
  int pas = (N << 16) / (2 * o.r); const uint8_t *A = tache_a + (o.m % 6) * N * N, *L = tache_l + (o.m % 6) * N * N;
  for (int y = y0; y < y1; y++) {
    int j = (y - o.y + o.r) * pas >> 16, v = j * N, u = (x0 - o.x + o.r) * pas;
    for (int x = x0; x < x1; x++, u += pas) {
      int i = v + (u >> 16), a = A[i]; uint16_t p = o.c, &d = b[(y - cy) * C + x - cx];
      if (a < 248 && o.k && ((x - o.x) * (x - o.x) + (y - o.y) * (y - o.y)) * 5 < o.r * o.r * 3) d = mel(d, logo(x, y), o.k);   // comble les creux entre les taches
      if (a < 8) continue;
      if (o.k < 32) { int l = L[i] - 128; if (l > 4) p = mel(p, 0xFFFF, l >> 2); else if (l < -4) p = mel(p, 0, -l >> 2); if (o.blanc) p = mel(p, 0xFFFF, o.blanc); }
      if (o.k) p = mel(p, logo(x, y), o.k);
      d = a > 247 ? p : mel(d, p, a >> 3);
    }
  }
}
static bool pres(const Trait &o, int cx, int cy) {    // le trait passe-t-il dans ce carre ?
  float px = cx + 7.5f - o.x0, py = cy + 7.5f - o.y0, u = (px * o.dx + py * o.dy) * o.i2; u = u < 0 ? 0 : u > 1 ? 1 : u;
  px -= u * o.dx; py -= u * o.dy; float m = 11.5f + o.w; return px * px + py * py < m * m;
}
static void trait(const Trait &o, uint16_t *b, int cx, int cy) {
  if (!pres(o, cx, cy)) return;
  for (int y = 0; y < C; y++) for (int x = 0; x < C; x++) {
    float px = cx + x - o.x0, py = cy + y - o.y0, u = (px * o.dx + py * o.dy) * o.i2; if (u <= 0 || u > 1) continue;
    px -= u * o.dx; py -= u * o.dy; float w = .4f + o.w * u, e = px * px + py * py; if (e >= (w + .6f) * (w + .6f)) continue;
    e = w + .6f - sqrtf(e); if (e > 1) e = 1; uint16_t &d = b[y * C + x]; d = mel(d, o.c, (int)(24 * u * u * e));
  }
}
static void point(const Point &o, uint16_t *b, int cx, int cy) {
  int x0 = (int)floorf(o.x - o.r), x1 = (int)(o.x + o.r) + 2, y0 = (int)floorf(o.y - o.r), y1 = (int)(o.y + o.r) + 2;
  if (x0 < cx) x0 = cx; if (y0 < cy) y0 = cy; if (x1 > cx + C) x1 = cx + C; if (y1 > cy + C) y1 = cy + C;
  float hx = o.x - o.r * .35f, hy = o.y - o.r * .35f;
  for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
    float e = o.r + .5f - sqrtf((x - o.x) * (x - o.x) + (y - o.y) * (y - o.y)); if (e <= 0) continue; if (e > 1) e = 1;
    uint16_t p = o.c; if (o.r > 2.5f && o.a > 24) { float g = 1 - ((x - hx) * (x - hx) + (y - hy) * (y - hy)) / (o.r * o.r * .3f); if (g > 0) p = mel(p, 0xFFFF, (int)(g * 28)); }
    uint16_t &d = b[(y - cy) * C + x - cx]; d = mel(d, p, (int)(e * o.a));
  }
}
// Logo entoure de son halo, prepare une fois
static void prepareHalo(uint16_t *z) {
  for (int y = 0; y < H; y++) {
    int j = y >> 3, fy = y & 7; const uint8_t *p = halo + j * 129 * 3, *q = p + 129 * 3;
    for (int x = 0; x < W; x++) {
      int i = (x >> 3) * 3, fx = x & 7, c[3], tr = (((x ^ y) & 1) << 1 | (y & 1)) * 2 - 3;       // trame contre les bandes
      uint16_t l = logo(x, y); int b[3] = {(l >> 11) * 255 / 31, (l >> 5 & 63) * 255 / 63, (l & 31) * 255 / 31};
      for (int k = 0; k < 3; k++) { c[k] = ((p[i + k] * (8 - fx) + p[i + 3 + k] * fx) * (8 - fy) + (q[i + k] * (8 - fx) + q[i + 3 + k] * fx) * fy) >> 6; c[k] = c[k] * 5 / 8; c[k] += b[k] * (255 - c[k]) / 255 + (c[k] > 3 ? tr : 0); if (c[k] > 255) c[k] = 255; if (c[k] < 0) c[k] = 0; }
      z[y * W + x] = (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3;
    }
  }
}
void accueil(const AccueilSortie &s, uint16_t *travail) {
  uint16_t *fond = travail, *lueur = travail + W * H; memset(fond, 0, W * H * 2); memset(sale, 0xFF, sizeof(sale)); prepareHalo(lueur);
  static uint8_t cuit[MAXT]; memset(cuit, 0, sizeof(cuit)); static Tache T[MAXT]; static Point P[700]; static Trait Q[60];
  const int nt = nb_tirs < MAXT ? nb_tirs : MAXT, FIN = tirs[nt - 1][0] + VOL + 60; int images = 0; bool propre = false; uint32_t t0 = s.ms();
  while (!s.passe()) {
    int t = s.ms() - t0; if (t > FIN + ALLUME + REFLET + TENUE && propre && images % 2 == 0) break;
    int nT = 0, nP = 0, nQ = 0;
    for (int i = 0; i < nt; i++) {
      const int16_t *q = tirs[i]; int d = t - q[0]; if (d < 0) break;
      if (d > VOL + GOUTTE && cuit[i]) continue;
      int X = LX + q[1], Y = LY + q[2]; uint16_t c = q[4];
      if (d < VOL) {                                  // deux canons hors champ, en bas a gauche et a droite
        bool g = q[1] < LW / 2; if (alea(i, 9) < .18f) g = !g;
        float ox = g ? -70 + 190 * alea(i, 1) : W + 70 - 190 * alea(i, 1), oy = H + 30 + 60 * alea(i, 2), arc = 26 + 40 * alea(i, 3);
        float bx[2], by[2], br = 0;
        for (int k = 0; k < 2; k++) {                 // position il y a 45 ms, puis maintenant
          float f = (d - (k ? 0 : 45)) / (float)VOL; if (f < 0) f = 0; float e = 1 - (1 - f) * (1 - f) * (1 - .35f * f);
          bx[k] = ox + (X - ox) * e; by[k] = oy + (Y - oy) * e - arc * sinf(f * 3.1416f); br = 9.5f - 6.2f * e;
        }
        float dx = bx[1] - bx[0], dy = by[1] - by[0], l2 = dx * dx + dy * dy;
        if (l2 > 4 && nQ < 60) {
          Trait &v = Q[nQ++]; v = {bx[0], by[0], dx, dy, 1 / l2, br * .8f, c}; int xa = fminf(bx[0], bx[1]) - 10, xb = fmaxf(bx[0], bx[1]) + 10, ya = fminf(by[0], by[1]) - 10, yb = fmaxf(by[0], by[1]) + 10;
          for (int cy = ya < 0 ? 0 : ya & ~15; cy <= yb && cy < H; cy += C) for (int cx = xa < 0 ? 0 : xa & ~15; cx <= xb && cx < W; cx += C) if (pres(v, cx, cy)) sale[cy / C * CW + cx / C] |= 1;
        }
        if (nP < 690) P[nP++] = {bx[1], by[1], br, 32, c};
        continue;
      }
      d -= VOL;
      if (!cuit[i]) {
        Tache &b = T[nT++]; float f = d < ETALE ? d / (float)ETALE : 1; f = 1 - (1 - f) * (1 - f); uint32_t h = hasard(i + 77);
        b.x = X; b.y = Y; b.r = q[3] * (.4f + .6f * f); b.m = (h >> 8) % 6; b.c = c; b.blanc = d < 70 ? 24 - d * 24 / 70 : 0;
        b.k = d < ATTEND ? 0 : (d - ATTEND) * 32 / FOND > 32 ? 32 : (d - ATTEND) * 32 / FOND;
        if (d >= VIE) {                               // tache finie : elle devient du logo, pour de bon
          b.k = 32; b.r = q[3]; cuit[i] = 1; uint16_t z[C * C];
          for (int cy = (Y - b.r) & ~15; cy < Y + b.r; cy += C) for (int cx = (X - b.r) & ~15; cx < X + b.r; cx += C) {
            if (cx < 0 || cy < 0 || cx >= W || cy >= H) continue;
            int n = H - cy < C ? H - cy : C;
            for (int j = 0; j < n; j++) memcpy(z + j * C, fond + (cy + j) * W + cx, C * 2);
            tache(b, z, cx, cy);
            for (int j = 0; j < n; j++) memcpy(fond + (cy + j) * W + cx, z + j * C, C * 2);
          }
        }
        marque(b.x - b.r - 1, b.y - b.r - 1, b.x + b.r + 1, b.y + b.r + 1);
      }
      if (d < GOUTTE) for (int k = 0; k < NG && nP < 690; k++) {     // fines gouttes projetees
        float an = 6.2832f * alea(i, 20 + k), v = 70 + 190 * alea(i, 30 + k), u = d / 1000.0f, fr = (1 - expf(-5 * u)) / 5, r = .9f + 1.7f * alea(i, 40 + k);
        Point &p = P[nP++]; p.x = X + cosf(an) * v * fr * 1.6f; p.y = Y + sinf(an) * v * fr * 1.6f + 300 * u * u; p.r = r * (1 - .4f * d / GOUTTE); p.a = 30 - 30 * d / GOUTTE; p.c = k ? c : mel(c, 0xFFFF, 14);
      }
    }
    for (int k = 0; k < nP; k++) marque(P[k].x - P[k].r - 2, P[k].y - P[k].r - 2, P[k].x + P[k].r + 2, P[k].y + P[k].r + 2);
    // Allumage : le logo complet monte, avec son halo
    float fa = (t - FIN) / (float)ALLUME; fa = fa < 0 ? 0 : fa > 1 ? 1 : fa; int fin = (int)(32 * fa * fa * (3 - 2 * fa) + .01f);
    propre = fin == 32 && t > FIN + ALLUME + REFLET;
    int band = t < FIN + ALLUME - 150 ? -9999 : (t - FIN - ALLUME + 150) * (LW + LH / 2 + 200) / REFLET - 100;
    if (fin && t < FIN + ALLUME + 200) marque(0, 0, W - 1, H - 1);
    else if (band > -9999 && band < LW + LH / 2 + 160) marque(LX, LY, LX + LW - 1, LY + LH - 1);
    uint16_t *fb = s.tampon();
    auto lignes = [&](int part) { uint16_t z[C * C];        // un coeur fait les rangees paires, l'autre les impaires
    for (int j = part; j < CH; j += 2) for (int i = 0; i < CW; i++) {
      uint8_t &m = sale[j * CW + i]; if (!m) continue;
      int cx = i * C, cy = j * C, n = H - cy < C ? H - cy : C; const uint16_t *src = fin == 32 ? lueur : fond;
      for (int y = 0; y < n; y++) memcpy(z + y * C, src + (cy + y) * W + cx, C * 2);
      if (fin && fin < 32) for (int y = 0; y < n; y++) { const uint16_t *l = lueur + (cy + y) * W + cx; for (int x = 0; x < C; x++) z[y * C + x] = mel(z[y * C + x], l[x], fin); }
      for (int k = 0; k < nT; k++) tache(T[k], z, cx, cy);
      for (int k = 0; k < nQ; k++) trait(Q[k], z, cx, cy);
      for (int k = 0; k < nP; k++) { const Point &p = P[k]; if (p.x + p.r + 1 >= cx && p.x - p.r - 1 < cx + C && p.y + p.r + 1 >= cy && p.y - p.r - 1 < cy + C) point(p, z, cx, cy); }
      if (band > -9999) for (int y = 0; y < n; y++) for (int x = 0; x < C; x++) {
        int q = cx + x - LX + (cy + y - LY) / 2 - band; q = q < 0 ? -q : q; if (q < 56 && logo(cx + x, cy + y) & 0xC618) z[y * C + x] = mel(z[y * C + x], 0xFFFF, (56 - q) / 2 > 24 ? 24 : (56 - q) / 2);
      }
      for (int y = 0; y < n; y++) memcpy(fb + (cy + y) * W + cx, z + y * C, C * 2);
      m = (m << 1) & 7;                               // a refaire aussi dans les deux images suivantes
    } };
    s.deux([](void *f, int part) { (*(decltype(lignes) *)f)(part); }, &lignes);
    s.montre(); images++;
  }
}
