#pragma GCC optimize("O3")
// Les billes sont dessinees a l'avance sur PC (outils_animation) et rangees compressees dans anim.c : la carte n'a plus qu'a les copier.
// L'allumage et le reflet sont calcules ici. Tout avance d'une image par rafraichissement de la dalle, 24 par seconde.
// Un seul coeur travaille, celui qui alimente la dalle : a deux, la PSRAM sature et des bandes s'affichent au mauvais endroit.
#include "accueil.h"
#include <string.h>
extern "C" const uint32_t anim_billes[], anim_net[], anim_images, anim_billes_taille, anim_billes_brut, anim_net_taille;
static const int EW = 1024, EH = 600, W = 512, H = 300, G = 8, NG = W / G, LX = 139, LY = 14, LW = 234, LH = 260;     // G : points par groupe
static const int IPS = 24, ALLUME = 520, REFLET = 620, TENUE = 500; static const uint32_t NET = EW * EH * 2, IMAGE = W * H * 2;

static inline uint32_t et(uint32_t c) { return (c | c << 16) & 0x07E0F81F; }
static inline uint16_t rt(uint32_t c) { c &= 0x07E0F81F; return c | c >> 16; }
static inline uint16_t mel(uint16_t a, uint16_t b, int k) { uint32_t x = et(a), y = et(b); return rt(x + (((y - x) * k) >> 5)); }   // k de 0 a 32

// Decompression LZ4, un bloc. Vrai si tout est lu et que la taille est juste.
static bool ouvre(const uint8_t *s, uint32_t ns, uint8_t *d, uint32_t nd) {
  const uint8_t *fs = s + ns, *d0 = d, *fd = d + nd;
  while (s < fs) {
    uint32_t c = *s++, n = c >> 4; if (n == 15) for (uint8_t x = 255; x == 255 && s < fs;) n += x = *s++;
    if (n > (uint32_t)(fs - s) || n > (uint32_t)(fd - d)) return false;
    memcpy(d, s, n); d += n; s += n; if (s == fs) return d == fd;
    if (fs - s < 2) return false;
    uint32_t o = s[0] | s[1] << 8; s += 2; n = c & 15; if (n == 15) for (uint8_t x = 255; x == 255 && s < fs;) n += x = *s++;
    n += 4; if (!o || o > (uint32_t)(d - d0) || n > (uint32_t)(fd - d)) return false;
    const uint8_t *q = d - o; if (o >= n) { memcpy(d, q, n); d += n; } else while (n--) *d++ = *q++;
  }
  return false;
}
uint32_t accueilTravail() { uint32_t b = (anim_billes_brut + 3) & ~3u; return 3 * IMAGE + (b > NET ? b : NET); }

static uint8_t change[H][NG / 8], avant[H][NG / 8];     // groupes modifies dans cette image et dans la precedente
static uint16_t *vue;                                   // image en cours, 512 x 300
// L'image cachee date d'il y a deux tours : il faut y ecrire les groupes modifies dans cette image et dans la precedente, en doublant chaque point
static void pose(uint16_t *fb, int y) {
  for (int o = 0; o < NG / 8; o++) {
    uint32_t m = change[y][o] | avant[y][o]; avant[y][o] = change[y][o]; change[y][o] = 0;
    for (; m; m &= m - 1) {
      int x = (o * 8 + __builtin_ctz(m)) * G; const uint16_t *p = vue + y * W + x; uint32_t d[G]; for (int i = 0; i < G; i++) d[i] = p[i] * 0x10001u;
      uint16_t *l = fb + 2 * y * EW + 2 * x; memcpy(l, d, sizeof(d)); memcpy(l + EW, d, sizeof(d));
    }
  }
}
static inline void range(int y, int g, const uint16_t *p) { uint16_t *v = vue + y * W + g * G; if (memcmp(v, p, 2 * G)) { memcpy(v, p, 2 * G); change[y][g >> 3] |= 1 << (g & 7); } }

bool accueil(const AccueilSortie &s, uint16_t *travail) {
  uint16_t *logo = travail + W * H, *lueur = logo + W * H; vue = travail; uint8_t *flux = (uint8_t *)(lueur + W * H);
  memset(vue, 0, IMAGE); memset(change, 0, sizeof(change)); memset(avant, 0, sizeof(avant));
  for (int k = 0; k < 2; k++) { memset(s.tampon(), 0, NET); s.montre(); }
  // Logo allume en demi-resolution, tire du logo net
  if (!ouvre((const uint8_t *)anim_net, anim_net_taille, flux, NET)) return false;
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const uint16_t *p = (uint16_t *)flux + 2 * y * EW + 2 * x; lueur[y * W + x] = mel(mel(p[0], p[1], 16), mel(p[EW], p[EW + 1], 16), 16); }
  if (!ouvre((const uint8_t *)anim_billes, anim_billes_taille, flux, anim_billes_brut)) return false;
  // Billes
  const uint8_t *f = flux, *fin = flux + anim_billes_brut;
  for (uint32_t n = 0; n < anim_images; n++) {
    if (s.passe()) return true;
    if (fin - f < (int)sizeof(change)) return false;
    memcpy(change, f, sizeof(change)); f += sizeof(change); uint16_t *fb = s.tampon();
    for (int y = 0; y < H; y++) {
      for (int o = 0; o < NG / 8; o++) for (uint32_t m = change[y][o]; m; m &= m - 1) { if (fin - f < 2 * G) return false; memcpy(vue + y * W + (o * 8 + __builtin_ctz(m)) * G, f, 2 * G); f += 2 * G; }
      pose(fb, y);
    }
    s.montre();
  }
  // Allumage : le halo monte, puis un reflet passe
  memcpy(logo, vue, IMAGE); int kAvant = 0, bAvant = -9999;
  for (int n = 1;; n++) {
    int t = n * 1000 / IPS; if (s.passe()) return true; if (t > ALLUME + REFLET) break;
    float a = t / (float)ALLUME; if (a > 1) a = 1; int k = (int)(32 * a * a * (3 - 2 * a) + .01f), band = t < ALLUME - 150 ? -9999 : (t - ALLUME + 150) * (LW + LH / 2 + 100) / REFLET - 50;
    uint16_t *fb = s.tampon();
    for (int y = 0; y < H; y++) {
      for (int g = 0; g < NG; g++) {
        int q = g * G - LX + (y - LY) / 2; bool ici = q - band > -28 - G && q - band < 28, la = q - bAvant > -28 - G && q - bAvant < 28;
        if (k == kAvant && !ici && !la) continue;
        const uint16_t *l = lueur + y * W + g * G, *o = logo + y * W + g * G; uint16_t p[G];
        for (int i = 0; i < G; i++) {
          p[i] = k == 32 ? l[i] : mel(o[i], l[i], k); if (!ici) continue;
          int e = q + i - band; e = e < 0 ? -e : e; if (e >= 28) continue;
          int r = o[i] >> 11, v = o[i] >> 6 & 31, u = o[i] & 31; if (v > r) r = v; if (u > r) r = u;       // reflet dose par l'eclat du logo : bords doux
          r = (r - 4) / 4; if (r > 0) p[i] = mel(p[i], 0xFFFF, (28 - e > 24 ? 24 : 28 - e) * (r > 4 ? 4 : r) / 4);
        }
        range(y, g, p);
      }
      pose(fb, y);
    }
    kAvant = k; bAvant = band; s.montre();
  }
  // Logo net, en pleine resolution, puis pause
  for (int k = 0; k < 2 + TENUE * IPS / 1000 && !s.passe(); k++) { if (k < 2 && !ouvre((const uint8_t *)anim_net, anim_net_taille, (uint8_t *)s.tampon(), NET)) return false; s.montre(); }
  return true;
}
