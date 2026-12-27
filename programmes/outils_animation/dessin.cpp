#pragma GCC optimize("O3")
#include "dessin.h"
#include <math.h>
#include <atomic>
#include <string.h>
extern "C" const uint16_t logo_px[]; extern "C" const uint8_t tache_a[], tache_l[], halo[]; extern "C" const int16_t tirs[][5]; extern "C" const int nb_tirs;
// Tout ce qui bouge est calcule en demi-resolution (512 x 300) puis double a l'affichage ; le logo final est redessine en 1024 x 600.
static const int EW = 1024, EH = 600, ELW = 468, ELH = 520, ELX = (EW - ELW) / 2, ELY = 28, EN = 72;      // ecran et images d'origine
static const int W = EW / 2, H = EH / 2, LW = ELW / 2, LH = ELH / 2, LX = ELX / 2, LY = ELY / 2, N = EN / 2, C = 8, CW = W / C, CH = (H + C - 1) / C, MAXT = 320;
static_assert(ACCUEIL_TRAVAIL >= (2 * W * H + LW * LH) * 2 + 2 * 6 * N * N, "memoire de travail trop petite");
// Durees en ms : vol, eclatement, peinture pure, passage au logo, gouttes
static const int VOL = 230, ETALE = 90, ATTEND = 110, FOND = 260, GOUTTE = 420, VIE = ATTEND + FOND, NG = 4;
static const int ALLUME = 520, REFLET = 620, TENUE = 500;

static inline uint32_t et(uint32_t c) { return (c | c << 16) & 0x07E0F81F; }
static inline uint16_t rt(uint32_t c) { c &= 0x07E0F81F; return c | c >> 16; }
static inline uint16_t mel(uint16_t a, uint16_t b, int k) { uint32_t x = et(a), y = et(b); return rt(x + (((y - x) * k) >> 5)); }   // k de 0 a 32
static uint16_t *petit; static uint8_t *petit_a, *petit_l;             // logo et taches en demi-resolution
static inline uint16_t logo(int x, int y) { x -= LX; y -= LY; return x >= 0 && y >= 0 && x < LW && y < LH ? petit[y * LW + x] : 0; }
static inline uint32_t hasard(uint32_t s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s * 2654435761u; }
static float alea(uint32_t s, int k) { return (hasard(s * 7919 + k * 104729 + 1) >> 8) / 16777216.0f; }

struct Tache { int16_t x, y, r; uint8_t k, m, blanc; uint16_t c; };
struct Trait { float x0, y0, dx, dy, i2, w; uint16_t c; };             // trainee effilee, de la queue vers la bille
struct Point { float x, y, r; uint8_t a; uint16_t c; };              // petite bille adoucie, opacite a de 0 a 32
// Carres a redessiner. BOUGE : maintenant, puis deux images plus tard, quand la meme image de la dalle revient et qu'il faut effacer.
// RESTE : le fond a change pour de bon, il faut aussi l'ecrire dans l'autre image, au tour suivant.
enum { BOUGE = 1, RESTE = 1 | 8, A_FAIRE = 1 | 4 | 16, SUITE = 2 | 4 | 16 };
static uint8_t sale[CW * CH];
static void marque(int x0, int y0, int x1, int y1, int quoi = BOUGE) {
  if (x1 < 0 || y1 < 0 || x0 >= W || y0 >= H) return;
  x0 = x0 < 0 ? 0 : x0 / C; y0 = y0 < 0 ? 0 : y0 / C; x1 = x1 >= W ? CW - 1 : x1 / C; y1 = y1 >= H ? CH - 1 : y1 / C;
  for (int j = y0; j <= y1; j++) for (int i = x0; i <= x1; i++) sale[j * CW + i] |= quoi;
}
static void tache(const Tache &o, uint16_t *b, int cx, int cy) {
  int x0 = o.x - o.r > cx ? o.x - o.r : cx, x1 = o.x + o.r < cx + C ? o.x + o.r : cx + C, y0 = o.y - o.r > cy ? o.y - o.r : cy, y1 = o.y + o.r < cy + C ? o.y + o.r : cy + C;
  if (x0 >= x1 || y0 >= y1) return;
  int pas = (N << 16) / (2 * o.r); const uint8_t *A = petit_a + (o.m % 6) * N * N, *L = petit_l + (o.m % 6) * N * N;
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
  float px = cx + 3.5f - o.x0, py = cy + 3.5f - o.y0, u = (px * o.dx + py * o.dy) * o.i2; u = u < 0 ? 0 : u > 1 ? 1 : u;
  px -= u * o.dx; py -= u * o.dy; float m = 5.9f + o.w; return px * px + py * py < m * m;
}
static void trait(const Trait &o, uint16_t *b, int cx, int cy) {
  if (!pres(o, cx, cy)) return;
  for (int y = 0; y < C; y++) for (int x = 0; x < C; x++) {
    float px = cx + x - o.x0, py = cy + y - o.y0, u = (px * o.dx + py * o.dy) * o.i2; if (u <= 0 || u > 1) continue;
    px -= u * o.dx; py -= u * o.dy; float w = .2f + o.w * u, e = px * px + py * py; if (e >= (w + .6f) * (w + .6f)) continue;
    e = w + .6f - sqrtf(e); if (e > 1) e = 1; uint16_t &d = b[y * C + x]; d = mel(d, o.c, (int)(24 * u * u * e));
  }
}
static void point(const Point &o, uint16_t *b, int cx, int cy) {
  int x0 = (int)floorf(o.x - o.r), x1 = (int)(o.x + o.r) + 2, y0 = (int)floorf(o.y - o.r), y1 = (int)(o.y + o.r) + 2;
  if (x0 < cx) x0 = cx; if (y0 < cy) y0 = cy; if (x1 > cx + C) x1 = cx + C; if (y1 > cy + C) y1 = cy + C;
  float hx = o.x - o.r * .35f, hy = o.y - o.r * .35f;
  for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
    float e = o.r + .5f - sqrtf((x - o.x) * (x - o.x) + (y - o.y) * (y - o.y)); if (e <= 0) continue; if (e > 1) e = 1;
    uint16_t p = o.c; if (o.r > 1.25f && o.a > 24) { float g = 1 - ((x - hx) * (x - hx) + (y - hy) * (y - hy)) / (o.r * o.r * .3f); if (g > 0) p = mel(p, 0xFFFF, (int)(g * 28)); }
    uint16_t &d = b[(y - cy) * C + x - cx]; d = mel(d, p, (int)(e * o.a));
  }
}
// Moyenne de 2 x 2 : logo, puis taches
static void prepareImages() {
  for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) {
    const uint16_t *p = logo_px + 2 * y * ELW + 2 * x; petit[y * LW + x] = mel(mel(p[0], p[1], 16), mel(p[ELW], p[ELW + 1], 16), 16);
  }
  for (int m = 0; m < 6; m++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
    int i = (m * EN + 2 * y) * EN + 2 * x, o = (m * N + y) * N + x;
    petit_a[o] = (tache_a[i] + tache_a[i + 1] + tache_a[i + EN] + tache_a[i + EN + 1] + 2) >> 2;
    petit_l[o] = (tache_l[i] + tache_l[i + 1] + tache_l[i + EN] + tache_l[i + EN + 1] + 2) >> 2;
  }
}
// Un point du logo entoure de son halo ; x, y : place sur l'ecran, l : couleur du logo, tr : trame contre les bandes
static inline uint16_t avecHalo(int x, int y, uint16_t l, int tr) {
  const uint8_t *p = halo + ((y >> 3) * 129 + (x >> 3)) * 3, *q = p + 129 * 3; int fx = x & 7, fy = y & 7, c[3];
  if (!(l | p[0] | p[1] | p[2] | p[3] | p[4] | p[5] | q[0] | q[1] | q[2] | q[3] | q[4] | q[5])) return 0;
  int b[3] = {(l >> 11) * 255 / 31, (l >> 5 & 63) * 255 / 63, (l & 31) * 255 / 31};
  for (int k = 0; k < 3; k++) { c[k] = ((p[k] * (8 - fx) + p[3 + k] * fx) * (8 - fy) + (q[k] * (8 - fx) + q[3 + k] * fx) * fy) >> 6; c[k] = c[k] * 5 / 8; c[k] += b[k] * (255 - c[k]) / 255 + (c[k] > 3 ? tr : 0); if (c[k] > 255) c[k] = 255; if (c[k] < 0) c[k] = 0; }
  return (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3;
}
static inline int trame(int x, int y) { return (((x ^ y) & 1) << 1 | (y & 1)) * 2 - 3; }
static uint8_t eclaire[CW * CH];                       // carres touches par le halo ou le logo
static void prepareHalo(uint16_t *z) {
  memset(eclaire, 0, sizeof(eclaire));
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if ((z[y * W + x] = avecHalo(2 * x, 2 * y, logo(x, y), trame(x, y)))) eclaire[y / C * CW + x / C] = 1;
}
static void carresNets(uint16_t *fb, int j) {           // logo final en pleine resolution, une rangee de carres ; le reste est deja noir
  for (int i = 0; i < CW; i++) if (eclaire[j * CW + i]) for (int y = 2 * j * C; y < 2 * (j + 1) * C && y < EH; y++) for (int x = 2 * i * C; x < 2 * (i + 1) * C; x++) {
    int u = x - ELX, v = y - ELY; fb[y * EW + x] = avecHalo(x, y, u >= 0 && v >= 0 && u < ELW && v < ELH ? logo_px[v * ELW + u] : 0, trame(x, y));
  }
}
// Les deux coeurs prennent les rangees une par une.
// Quand presque tout est de la copie (allumage, reflet, logo net), un seul coeur travaille, celui qui alimente la dalle :
// a deux, la PSRAM sature et des bandes de l'image s'affichent au mauvais endroit (vu sur la vraie carte avec la 0.9.2).
template <class F> static void rangees(const AccueilSortie &s, F &f, bool seul) {
  if (seul) { for (int j = 0; j < CH; j++) f(j); return; }
  struct Lot { F &f; std::atomic<int> j; } l{f, {0}};
  s.deux([](void *p, int) { Lot &l = *(Lot *)p; for (int j; (j = l.j++) < CH;) l.f(j); }, &l);
}
void accueil(const AccueilSortie &s, uint16_t *travail) {
  uint16_t *fond = travail, *lueur = fond + W * H; petit = lueur + W * H; petit_a = (uint8_t *)(petit + LW * LH); petit_l = petit_a + 6 * N * N;
  memset(fond, 0, W * H * 2); memset(sale, RESTE, sizeof(sale)); prepareImages(); prepareHalo(lueur);
  static uint8_t cuit[MAXT]; memset(cuit, 0, sizeof(cuit)); static Tache T[MAXT]; static Point P[700]; static Trait Q[60];
  const int nt = nb_tirs < MAXT ? nb_tirs : MAXT, FIN = tirs[nt - 1][0] + VOL + VIE + 10; int images = 0; bool monte = false; uint32_t t0 = s.ms();
  while (!s.passe()) {
    int t = s.ms() - t0; if (monte && t > FIN + ALLUME + REFLET) break;
    int nT = 0, nP = 0, nQ = 0;
    for (int i = 0; i < nt; i++) {
      const int16_t *q = tirs[i]; int d = t - q[0]; if (d < 0) break;
      if (d > VOL + GOUTTE && cuit[i]) continue;
      int X = LX + q[1] / 2, Y = LY + q[2] / 2; uint16_t c = q[4];
      if (d < VOL) {                                  // deux canons hors champ, en bas a gauche et a droite
        bool g = q[1] < LW; if (alea(i, 9) < .18f) g = !g;
        float ox = g ? -35 + 95 * alea(i, 1) : W + 35 - 95 * alea(i, 1), oy = H + 15 + 30 * alea(i, 2), arc = 13 + 20 * alea(i, 3);
        float bx[2], by[2], br = 0;
        for (int k = 0; k < 2; k++) {                 // position il y a 45 ms, puis maintenant
          float f = (d - (k ? 0 : 45)) / (float)VOL; if (f < 0) f = 0; float e = 1 - (1 - f) * (1 - f) * (1 - .35f * f);
          bx[k] = ox + (X - ox) * e; by[k] = oy + (Y - oy) * e - arc * sinf(f * 3.1416f); br = 4.75f - 3.1f * e;
        }
        float dx = bx[1] - bx[0], dy = by[1] - by[0], l2 = dx * dx + dy * dy;
        if (l2 > 1 && nQ < 60) {
          Trait &v = Q[nQ++]; v = {bx[0], by[0], dx, dy, 1 / l2, br * .8f, c}; int xa = fminf(bx[0], bx[1]) - 5, xb = fmaxf(bx[0], bx[1]) + 5, ya = fminf(by[0], by[1]) - 5, yb = fmaxf(by[0], by[1]) + 5;
          for (int cy = ya < 0 ? 0 : ya & ~(C - 1); cy <= yb && cy < H; cy += C) for (int cx = xa < 0 ? 0 : xa & ~(C - 1); cx <= xb && cx < W; cx += C) if (pres(v, cx, cy)) sale[cy / C * CW + cx / C] |= 1;
        }
        if (nP < 690) P[nP++] = {bx[1], by[1], br, 32, c};
        continue;
      }
      d -= VOL;
      if (!cuit[i]) {
        Tache &b = T[nT++]; float f = d < ETALE ? d / (float)ETALE : 1; f = 1 - (1 - f) * (1 - f); uint32_t h = hasard(i + 77);
        b.x = X; b.y = Y; b.r = q[3] * (.2f + .3f * f); b.m = (h >> 8) % 6; b.c = c; b.blanc = d < 70 ? 24 - d * 24 / 70 : 0;
        b.k = d < ATTEND ? 0 : (d - ATTEND) * 32 / FOND > 32 ? 32 : (d - ATTEND) * 32 / FOND;
        if (d >= VIE) {                               // tache finie : elle devient du logo, pour de bon
          b.k = 32; b.r = (q[3] + 1) / 2; cuit[i] = 1; uint16_t z[C * C];
          for (int cy = (Y - b.r) & ~(C - 1); cy < Y + b.r; cy += C) for (int cx = (X - b.r) & ~(C - 1); cx < X + b.r; cx += C) {
            if (cx < 0 || cy < 0 || cx >= W || cy >= H) continue;
            int n = H - cy < C ? H - cy : C;
            for (int j = 0; j < n; j++) memcpy(z + j * C, fond + (cy + j) * W + cx, C * 2);
            tache(b, z, cx, cy);
            for (int j = 0; j < n; j++) memcpy(fond + (cy + j) * W + cx, z + j * C, C * 2);
          }
        }
        marque(b.x - b.r - 1, b.y - b.r - 1, b.x + b.r + 1, b.y + b.r + 1, cuit[i] ? RESTE : BOUGE);
      }
      if (d < GOUTTE) for (int k = 0; k < NG && nP < 690; k++) {     // fines gouttes projetees
        float an = 6.2832f * alea(i, 20 + k), v = 35 + 95 * alea(i, 30 + k), u = d / 1000.0f, fr = (1 - expf(-5 * u)) / 5, r = .45f + .85f * alea(i, 40 + k);
        Point &p = P[nP++]; p.x = X + cosf(an) * v * fr * 1.6f; p.y = Y + sinf(an) * v * fr * 1.6f + 150 * u * u; p.r = r * (1 - .4f * d / GOUTTE); p.a = 30 - 30 * d / GOUTTE; p.c = k ? c : mel(c, 0xFFFF, 14);
      }
    }
    for (int k = 0; k < nP; k++) marque(P[k].x - P[k].r - 2, P[k].y - P[k].r - 2, P[k].x + P[k].r + 2, P[k].y + P[k].r + 2);
    // Allumage : le logo complet monte, avec son halo
    float fa = (t - FIN) / (float)ALLUME; fa = fa < 0 ? 0 : fa > 1 ? 1 : fa; int fin = (int)(32 * fa * fa * (3 - 2 * fa) + .01f);
    int band = t < FIN + ALLUME - 150 ? -9999 : (t - FIN - ALLUME + 150) * (LW + LH / 2 + 100) / REFLET - 50;
    if (fin && !monte) { for (int k = 0; k < CW * CH; k++) if (eclaire[k]) sale[k] |= fin == 32 ? RESTE : BOUGE; monte = fin == 32; }     // le reste de l'ecran est noir
    if (band > -9999) for (int j = LY / C; j <= (LY + LH - 1) / C; j++) for (int i = LX / C; i <= (LX + LW - 1) / C; i++) {     // seuls les carres sous le reflet
      int q = i * C + C / 2 - LX + (j * C + C / 2 - LY) / 2 - band; if (q > -28 - C && q < 28 + C) sale[j * CW + i] |= 1;
    }
    uint16_t *fb = s.tampon();
    auto ligne = [&](int j) { uint16_t z[C * C];
    int16_t ici[700], iT[MAXT], iQ[60]; int nI = 0, mT = 0, mQ = 0; const int ya = j * C, yb = ya + C;       // ce qui touche cette rangee
    for (int k = 0; k < nP; k++) if (P[k].y + P[k].r + 1 >= j * C && P[k].y - P[k].r - 1 < j * C + C) ici[nI++] = k;
    for (int k = 0; k < nT; k++) if (T[k].y + T[k].r > ya && T[k].y - T[k].r < yb) iT[mT++] = k;
    for (int k = 0; k < nQ; k++) { const Trait &o = Q[k]; float y1 = o.y0 + o.dy, w = o.w + 2; if (fmaxf(o.y0, y1) + w >= ya && fminf(o.y0, y1) - w <= yb) iQ[mQ++] = k; }
    for (int i = 0; i < CW; i++) {
      uint8_t &m = sale[j * CW + i]; if (!m) continue; const bool faire = m & A_FAIRE; m = (m << 1) & SUITE; if (!faire) continue;
      int cx = i * C, cy = j * C, n = H - cy < C ? H - cy : C; const uint16_t *src = fin == 32 ? lueur : fond;
      for (int y = 0; y < n; y++) memcpy(z + y * C, src + (cy + y) * W + cx, C * 2);
      if (fin && fin < 32) for (int y = 0; y < n; y++) { const uint16_t *l = lueur + (cy + y) * W + cx; for (int x = 0; x < C; x++) z[y * C + x] = mel(z[y * C + x], l[x], fin); }
      for (int k = 0; k < mT; k++) tache(T[iT[k]], z, cx, cy);
      for (int k = 0; k < mQ; k++) trait(Q[iQ[k]], z, cx, cy);
      for (int k = 0; k < nI; k++) { const Point &p = P[ici[k]]; if (p.x + p.r + 1 >= cx && p.x - p.r - 1 < cx + C) point(p, z, cx, cy); }
      if (band > -9999) for (int y = 0; y < n; y++) for (int x = 0; x < C; x++) {
        int q = cx + x - LX + (cy + y - LY) / 2 - band; q = q < 0 ? -q : q; if (q >= 28) continue;
        uint16_t p = logo(cx + x, cy + y); int f = p >> 11, v = p >> 6 & 31, u = p & 31; if (v > f) f = v; if (u > f) f = u;   // reflet dose par l'eclat du logo : bords doux
        f = (f - 4) / 4; if (f > 0) z[y * C + x] = mel(z[y * C + x], 0xFFFF, (28 - q > 24 ? 24 : 28 - q) * (f > 4 ? 4 : f) / 4);
      }
      for (int y = 0; y < n; y++) {                    // chaque point devient un carre de 2 x 2 sur l'ecran
        uint32_t d[C]; for (int x = 0; x < C; x++) d[x] = z[y * C + x] * 0x10001u;
        uint16_t *l = fb + 2 * (cy + y) * EW + 2 * cx; memcpy(l, d, sizeof(d)); memcpy(l + EW, d, sizeof(d));
      }
    } };
    rangees(s, ligne, fin > 0 || images < 3);
    s.montre(); images++;
  }
  // Rien ne bouge plus : logo en pleine resolution dans les deux images de la dalle, puis pause.
  uint32_t fin = 0; const bool saute = !monte; auto nette = [&](int j) { carresNets(s.tampon(), j); };
  for (int k = 0; !saute && !s.passe(); k++) {
    if (k >= 2 && s.ms() - fin > (uint32_t)TENUE) break;
    if (k < 2) rangees(s, nette, true);
    s.montre(); images++; if (!k) fin = s.ms();
  }
}
