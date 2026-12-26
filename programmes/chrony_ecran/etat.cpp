#include "etat.h"
#include <math.h>
static const float DIAM[3] = {17.3f, 12.7f, 10.9f};
float vitesse(const Etat &e, int i) { return e.tirs[i].v * (1 + e.r.correction / 100); }
bool  trop(const Etat &e, float v) { return v * MS2FPS > e.r.limite + 0.001f; }       // jamais arrondi vers le vert
bool  limiteProche(const Etat &e, float v) { return !trop(e, v) && v * MS2FPS > e.r.limite * 0.98f; }
float joules(const Etat &e, float v) { return e.l().masse[e.l().cal] / 2000 * v * v; }
float cadence(const Etat &e) {
  int f = e.nb - 1, i = f;
  while (i > 0 && e.tirs[i].t - e.tirs[i - 1].t < 700) i--;
  return f > i && e.tirs[f].t > e.tirs[i].t ? (f - i) * 1000.0f / (e.tirs[f].t - e.tirs[i].t) : 0;
}
float densite(const Etat &e) {
  float K = e.T + 273.15f, pv = e.H / 100 * 610.78f * powf(10, 7.5f * e.T / (e.T + 237.3f));
  return (e.P * 100 - pv) / (287.05f * K) + pv / (461.5f * K);
}
float vitesseA(const Etat &e, float v, float d) {
  float r = DIAM[e.l().cal] / 2000;
  return v * expf(-densite(e) * 0.47f * (float)M_PI * r * r / (2 * e.l().masse[e.l().cal] / 1000) * d);
}
Stat stats(const Etat &e) {
  Stat s = {e.nb, 0, 0, 1e9f, 0, 0};
  if (!e.nb) { s.mini = 0; return s; }
  for (int i = 0; i < e.nb; i++) { float v = vitesse(e, i); s.moy += v; if (v < s.mini) s.mini = v; if (v > s.maxi) s.maxi = v; if (trop(e, v)) s.hors++; }
  s.moy /= e.nb;
  for (int i = 0; i < e.nb; i++) { float d = vitesse(e, i) - s.moy; s.ecart += d * d; }
  s.ecart = e.nb > 1 ? sqrtf(s.ecart / (e.nb - 1)) : 0;
  return s;
}
void ajouteTir(Etat &e, float v, uint32_t t) {
  if (e.nb == MAX_TIRS) { for (int i = 1; i < MAX_TIRS; i++) e.tirs[i - 1] = e.tirs[i]; e.nb--; }
  e.tirs[e.nb++] = {v, t}; e.douteuse = false; e.choisi = -1;
}
void nouvelleSerie(Etat &e) {
  if (!e.nb) return;
  noteSerie(e);
  e.r.serie++; e.nb = 0; e.choisi = -1; e.douteuse = false;
}
void supprimeTir(Etat &e, int k) {
  if (k < 0 || k >= e.nb) return;
  if (k == e.nb - 1 && k > 0) e.douteuse = true;     // ne jamais montrer un ancien tir comme s'il venait d'arriver
  for (int i = k + 1; i < e.nb; i++) e.tirs[i - 1] = e.tirs[i];
  e.nb--; e.choisi = -1;
}
