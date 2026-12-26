#include "etat.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static float coef(const Etat &e) { return 1 + e.r.correction / 100; }
float cible(const Etat &e, const Lanceur &l) { float m = e.r.limite * 0.97f; return (l.vise < m ? l.vise : m) / MS2FPS; }
void lanceurNeuf(Lanceur &l, int k) { l = {}; snprintf(l.nom, sizeof(l.nom), "Lanceur %d", k); l.marque = l.modele = AUTRE; l.canon.modele = AUTRE; l.canon.demiPouces = 28; l.vise = 285; l.masse[0] = 3.0f; l.masse[1] = 1.2f; l.masse[2] = 0.7f; }
bool ajouteLanceur(Etat &e) { if (e.p.nb >= MAX_LANCEURS) return false; lanceurNeuf(e.p.l[e.p.nb], e.p.nb + 1); e.p.nb++; return true; }
void choisitLanceur(Etat &e, int i) { if (i < 0 || i >= e.p.nb || i == e.p.actif) return; nouvelleSerie(e); e.p.actif = i; }
void supprimeLanceur(Etat &e, int k) {
  if (e.p.nb < 2 || k < 0 || k >= e.p.nb) return;
  if (k == e.p.actif) { e.nb = 0; e.choisi = -1; e.douteuse = false; }
  int g = 0; for (int i = 0; i < e.c.nb; i++) { Note o = e.c.notes[i]; if (o.lanceur == k) continue; if (o.lanceur > k) o.lanceur--; e.c.notes[g++] = o; }
  e.c.nb = g; for (int i = k + 1; i < e.p.nb; i++) e.p.l[i - 1] = e.p.l[i];
  e.p.nb--; if (e.p.actif > k) e.p.actif--; if (e.p.actif >= e.p.nb) e.p.actif = 0;
}
static Note enCours(const Etat &e) {
  const Lanceur &l = e.l(); Stat s = stats(e); Note o = {}; float q = coef(e);
  o.date = e.maintenant; o.n = e.r.serie; o.lanceur = e.p.actif; o.canon = l.canon; o.cal = l.cal; o.co2 = l.co2; o.vis = l.vis; o.masse = (uint16_t)lroundf(l.masse[l.cal] * 100); o.limite = (uint16_t)lroundf(e.r.limite);
  o.tirs = s.n; o.hors = s.hors; o.moy = s.moy / q; o.ecart = s.ecart / q; o.mini = s.mini / q; o.maxi = s.maxi / q;
  o.meteo = e.meteo; if (e.meteo) { o.T10 = (int16_t)lroundf(e.T * 10); o.H = (uint8_t)lroundf(e.H); o.P = (uint16_t)lroundf(e.P); } return o;
}
void noteSerie(Etat &e) {
  if (!e.nb) return; Note o = enCours(e); Carnet &c = e.c;
  if (c.nb == MAX_NOTES) { int k = c.nb - 1; while (k > 0 && (c.notes[k].etat & VALIDE)) k--; retireNote(e, k); }   // plein : la plus vieille serie non validee s'en va
  memmove(c.notes + 1, c.notes, sizeof(Note) * c.nb); c.notes[0] = o; c.nb++;
}
bool peutValider(const Etat &e) { Stat s = stats(e); return s.n >= TIRS_MIN && !s.hors && !e.douteuse && !limiteProche(e, s.moy); }
void valideNote(Etat &e, int k, bool oui) {
  Carnet &c = e.c; if (k < 0 || k >= c.nb) return;
  if (!oui) { c.notes[k].etat &= ~VALIDE; return; }
  c.notes[k].etat |= VALIDE; int n = 0; for (int i = 0; i < c.nb; i++) if ((c.notes[i].etat & VALIDE) && ++n > MAX_NOTES * 3 / 4 && i != k) c.notes[i].etat &= ~VALIDE;   // garde de la place pour les nouvelles
}
void valideSerie(Etat &e) { if (!peutValider(e)) return; nouvelleSerie(e); valideNote(e, 0, true); }
Ressemble cherche(const Etat &e) {
  Ressemble r = {Ressemble::RIEN, -1, 0}; if (e.nb < 3 || e.douteuse) return r;
  const Lanceur &l = e.l(); float q = coef(e), meilleur[2] = {1e9f, 1e9f}; int qui[2] = {-1, -1};      // 0 : meme vis   1 : autre vis
  for (int i = 0; i < e.c.nb; i++) {
    const Note &o = e.c.notes[i]; if (!(o.etat & VALIDE) || o.lanceur != e.p.actif || o.cal != l.cal || o.co2 != l.co2 || !memeCanon(o.canon, l.canon) || trop(e, o.maxi * q)) continue;
    float dT = 3, dH = 0; if (e.meteo && o.meteo) { dT = fabsf(e.T - o.T10 / 10.0f); dH = fabsf(e.H - o.H); } if (dT > 6) continue;
    float s = dT + dH / 20 + i * 0.05f; int m = o.vis != l.vis; if (s < meilleur[m]) { meilleur[m] = s; qui[m] = i; }
  }
  Stat s = stats(e);
  if (qui[0] >= 0) { r.note = qui[0]; r.ecart = s.moy - e.c.notes[qui[0]].moy * q; r.quoi = fabsf(r.ecart) * MS2FPS <= 6 ? Ressemble::PAREIL : Ressemble::BOUGE; return r; }
  if (qui[1] < 0 || e.nb > 12) return r;
  if (!s.hors && fabsf(s.moy - cible(e, l)) * MS2FPS <= 4) return r;                                   // la vitesse est deja bonne
  r.note = qui[1]; r.ecart = s.moy - e.c.notes[qui[1]].moy * q; r.quoi = Ressemble::AUTRE_VIS; return r;
}
void retireNote(Etat &e, int k) {
  Carnet &c = e.c; if (k < 0 || k >= c.nb) return;
  memmove(c.notes + k, c.notes + k + 1, sizeof(Note) * (c.nb - 1 - k)); c.nb--;
}
void reprend(Etat &e, int k) {
  if (k < 0 || k >= e.c.nb) return; Note o = e.c.notes[k];
  nouvelleSerie(e); if (o.lanceur < e.p.nb) e.p.actif = o.lanceur;
  Lanceur &l = e.l(); l.canon = o.canon; l.cal = o.cal; l.co2 = o.co2; l.vis = o.vis; l.masse[l.cal] = o.masse / 100.0f;
}
int notesDe(const Etat &e, int l) { int n = 0; for (int i = 0; i < e.c.nb; i++) n += e.c.notes[i].lanceur == l; return n; }
int noteNumero(const Etat &e, int l, int k) { for (int i = 0; i < e.c.nb; i++) if (e.c.notes[i].lanceur == l && k-- == 0) return i; return -1; }
bool valide(const Parc &p) {
  if (p.version != 1 || !p.nb || p.nb > MAX_LANCEURS || p.actif >= p.nb) return false;
  for (int i = 0; i < p.nb; i++) { const Lanceur &l = p.l[i]; if (l.nom[19] || l.cal > 2 || !(l.vise >= 150 && l.vise <= 330)) return false; for (float m : l.masse) if (!(m >= .3f && m <= 5)) return false; }
  return true;
}
bool valide(const Carnet &c) {
  if (c.version != 1 || c.nb > MAX_NOTES) return false;
  for (int i = 0; i < c.nb; i++) if (c.notes[i].lanceur >= MAX_LANCEURS || c.notes[i].cal > 2 || !(c.notes[i].moy > 0 && c.notes[i].moy < 200)) return false;
  return true;
}
// Calendrier (algorithme de Howard Hinnant), heure locale
static int32_t jours(int a, int m, int j) { a -= m <= 2; int er = a / 400, ya = a - er * 400, da = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + j - 1; return er * 146097 + ya * 365 + ya / 4 - ya / 100 + da - 719468; }
Jour enJour(uint32_t t) {
  int32_t z = t / 86400 + 719468; int er = z / 146097, d = z - er * 146097, y = (d - d / 1460 + d / 36524 - d / 146096) / 365, da = d - (365 * y + y / 4 - y / 100), mp = (5 * da + 2) / 153;
  Jour r; r.j = da - (153 * mp + 2) / 5 + 1; r.m = mp + (mp < 10 ? 3 : -9); r.a = y + er * 400 + (r.m <= 2); r.h = t % 86400 / 3600; return r;
}
uint32_t enDate(Jour d) {
  static const int N[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; int n = N[d.m - 1] + (d.m == 2 && d.a % 4 == 0); if (d.j > n) d.j = n;
  return (uint32_t)jours(d.a, d.m, d.j) * 86400u + d.h * 3600u;
}
// Moindres carres : vitesse = a + parDegre * T + parCran * vis. On ne dit un effet que s'il depasse 2 fois son incertitude.
struct Point { float T, moy, ecart; int vis, tirs; bool meteo; };
Conseil conseille(const Etat &e) {
  Conseil r = {}; const Lanceur &c = e.l(); Point L[25]; int n = 0;                 // les 25 dernieres series utiles
  auto prend = [&](const Note &o) { L[n++] = {o.T10 / 10.0f, o.moy, o.ecart, o.vis, o.tirs, o.meteo != 0}; };
  if (e.nb >= TIRS_MIN) prend(enCours(e));
  for (int i = 0; i < e.c.nb && n < 25; i++) { const Note &o = e.c.notes[i]; if (o.lanceur == e.p.actif && memeCanon(o.canon, c.canon) && o.cal == c.cal && o.tirs >= TIRS_MIN) prend(o); }
  r.n = n; r.etape = Conseil::SERIES; if (n < 3) return r;
  bool met = e.meteo; for (int i = 0; i < n; i++) met = met && L[i].meteo;
  double mt = 0, mv = 0, my = 0, bruit = 0; float t0 = 1e9, t1 = -1e9; int v0 = 9999, v1 = -9999;
  for (int i = 0; i < n; i++) { Point &o = L[i]; mt += o.T; mv += o.vis; my += o.moy; bruit += o.ecart * o.ecart / o.tirs; if (o.T < t0) t0 = o.T; if (o.T > t1) t1 = o.T; if (o.vis < v0) v0 = o.vis; if (o.vis > v1) v1 = o.vis; }
  mt /= n; mv /= n; my /= n; bruit /= n;
  bool aT = met && t1 - t0 >= 5, aV = v1 > v0; double tt = 0, vv = 0, tv = 0, ty = 0, vy = 0;
  for (int i = 0; i < n; i++) { double t = L[i].T - mt, v = L[i].vis - mv, y = L[i].moy - my; tt += t * t; vv += v * v; tv += t * v; ty += t * y; vy += v * y; }
  if (!aV && !aT) { r.etape = Conseil::VIS; }
  if (aV && aT && (tt * vv - tv * tv < 0.2 * tt * vv)) { r.etape = Conseil::MELANGE; return r; }   // vis et temperature ont bouge ensemble
  int k = (aV ? 1 : 0) + (aT ? 1 : 0); if (n < k + 2) return r;
  double b = 0, g = 0, D = tt * vv - tv * tv;
  if (aV && aT) { b = (ty * vv - vy * tv) / D; g = (vy * tt - ty * tv) / D; } else if (aV) g = vy / vv; else if (aT) b = ty / tt;
  double s = 0; for (int i = 0; i < n; i++) { double d = L[i].moy - my - b * (L[i].T - mt) - g * (L[i].vis - mv); s += d * d; }
  s /= n - k - 1; if (s < bruit) s = bruit; if (s < 0.02) s = 0.02;
  double eb = aT ? sqrt(aV ? s * vv / D : s / tt) : 0, eg = aV ? sqrt(aT ? s * tt / D : s / vv) : 0;
  r.visSue = aV && fabs(g) > 2 * eg; r.tempSue = aT && fabs(b) > 2 * eb;
  float q = coef(e); r.parCran = g * q; r.parDegre = b * q;
  // Prevision a partir de la serie la plus recente
  if (met && (e.T < t0 - 5 || e.T > t1 + 5)) { r.etape = Conseil::METEO; return r; }
  float dT = met ? e.T - L[0].T : 0;
  r.ici = (L[0].moy + (r.tempSue ? b * dT : 0) + (r.visSue ? g * (c.vis - L[0].vis) : 0)) * q;
  if (!r.visSue) { r.prevu = c.vis == L[0].vis; r.etape = aV ? Conseil::FLOU : Conseil::VIS; return r; }
  r.prevu = c.vis >= v0 - 3 && c.vis <= v1 + 3;
  if (!r.prevu) { r.etape = Conseil::LOIN; return r; }
  // Cran entier le plus rapide qui ne depasse pas la vitesse visee, sans trop sortir de ce qui a ete essaye
  float x = c.vis + (cible(e, c) - r.ici) / r.parCran; int m = r.parCran > 0 ? (int)floorf(x + 1e-3f) : (int)ceilf(x - 1e-3f);
  bool loin = m > v1 + 3 || m < v0 - 3; if (m > v1 + 3) m = v1 + 3; if (m < v0 - 3) m = v0 - 3;
  float la = r.ici + r.parCran * (m - c.vis); if (loin && la > cible(e, c) + 0.01f) { r.etape = Conseil::LOIN; return r; }   // meme au bout, encore trop rapide
  r.propose = true; r.vis = m; r.la = la; r.etape = m == c.vis ? Conseil::BON : Conseil::MODIFIE; return r;
}
