#include "carte.h"
#include <memory>
#include <new>
static const char *DOS = "/chrony", *SERIES = "/chrony/series.csv", *VALIDES = "/chrony/valides.csv", *SAUVE = "/chrony/sauve.bin", *TEMP = "/chrony/sauve.tmp";
struct Paquet { uint32_t magie, taille; Reglages r; Parc p; Carnet c; uint32_t somme; };
static uint32_t somme(const Paquet &k) { uint32_t h = 2166136261u; for (size_t i = 0; i < offsetof(Paquet, somme); i++) h = (h ^ ((const uint8_t *)&k)[i]) * 16777619u; return h; }
static void fr(char *t, int n, float v, int d) { snprintf(t, n, "%.*f", d, v); for (; *t; t++) if (*t == '.') *t = ','; }
static const char ENTETE[] = "\xEF\xBB\xBFSérie;Date;Heure;Lanceur;Marque et modèle;Canon;Longueur (pouces);Diamètre intérieur;Calibre;Masse (g);Gaz;Réglage;Tirs;Moyenne (fps);Mini;Maxi;Écart type;Hors limite;Limite;Température (°C);Humidité (%);Pression (hPa)\r\n";
static bool ligne(File &f, const Etat &e, const Note &o) {
  static const char *CAL[3] = {".68", ".50", ".43"}; float q = (1 + e.r.correction / 100) * MS2FPS; const Lanceur &l = e.p.l[o.lanceur < e.p.nb ? o.lanceur : 0];
  char d[24] = ";", m[40], c[40], n[9][16] = {}, in[8] = "", t[400]; if (o.date) { Jour j = enJour(o.date); snprintf(d, 24, "%02d/%02d/%04d;%d", j.j, j.m, j.a, j.h); }
  if (l.marque == AUTRE) m[0] = 0; else nomComplet(m, 40, false, l.marque, l.modele);
  nomComplet(c, 40, true, o.canon.marque, o.canon.modele); fr(n[0], 16, o.canon.demiPouces / 2.0f, 1); if (o.canon.interieur) fr(in, 8, o.canon.interieur / 1000.0f, 3);
  fr(n[1], 16, o.masse / 100.0f, 2); fr(n[2], 16, o.moy * q, 1); fr(n[3], 16, o.mini * q, 1); fr(n[4], 16, o.maxi * q, 1); fr(n[5], 16, o.ecart * q, 1);
  if (o.meteo) { fr(n[6], 16, o.T10 / 10.0f, 1); snprintf(n[7], 16, "%d", o.H); snprintf(n[8], 16, "%d", o.P); }
  int k = snprintf(t, sizeof(t), "%d;%s;%s;%s;%s;%s;%s;%s;%s;%s;%d;%d;%s;%s;%s;%s;%d;%d;%s;%s;%s\r\n", o.n, d, l.nom, m, c, n[0], in, CAL[o.cal % 3], n[1], o.co2 ? "CO2" : "Air", o.vis, o.tirs, n[2], n[3], n[4], n[5], o.hors, o.limite, n[6], n[7], n[8]);
  return k > 0 && k < (int)sizeof(t) && f.write((const uint8_t *)t, k) == (size_t)k;
}
bool carteEcrit(fs::FS &f, Etat &e) {
  if (!f.exists(DOS) && !f.mkdir(DOS)) return false;
  bool neuf = false; for (int i = 0; i < e.c.nb; i++) neuf |= !(e.c.notes[i].etat & SUR_CARTE);
  if (neuf) {                                            // de la plus ancienne a la plus recente
    File s = f.open(SERIES, FILE_APPEND, true); if (!s) return false;
    bool ok = s.size() > 0 || s.write((const uint8_t *)ENTETE, sizeof(ENTETE) - 1) == sizeof(ENTETE) - 1;
    for (int i = e.c.nb - 1; i >= 0 && ok; i--) if (!(e.c.notes[i].etat & SUR_CARTE)) { ok = ligne(s, e, e.c.notes[i]); if (ok) e.c.notes[i].etat |= SUR_CARTE; }
    s.close(); if (!ok) return false;
  }
  File v = f.open(VALIDES, FILE_WRITE, true); if (!v) return false;
  bool ok = v.write((const uint8_t *)ENTETE, sizeof(ENTETE) - 1) == sizeof(ENTETE) - 1;
  for (int i = 0; i < e.c.nb && ok; i++) if (e.c.notes[i].etat & VALIDE) ok = ligne(v, e, e.c.notes[i]);
  v.close(); if (!ok) return false;
  std::unique_ptr<Paquet> k(new (std::nothrow) Paquet()); if (!k) return false;
  memset((void *)k.get(), 0, sizeof(Paquet)); k->magie = 0x43485231; k->taille = sizeof(Paquet); k->r = e.r; k->p = e.p; k->c = e.c; k->somme = somme(*k);
  File b = f.open(TEMP, FILE_WRITE, true); if (!b) return false;
  ok = b.write((const uint8_t *)k.get(), sizeof(Paquet)) == sizeof(Paquet); b.close(); if (!ok) return false;
  f.remove(SAUVE); return f.rename(TEMP, SAUVE);         // coupure entre les deux : le fichier temporaire est relu
}
bool carteLit(fs::FS &f, Etat &e) {
  std::unique_ptr<Paquet> k(new (std::nothrow) Paquet()); if (!k) return false;
  for (const char *n : {SAUVE, TEMP}) {
    if (!f.exists(n)) continue;
    File b = f.open(n, FILE_READ); if (!b) continue; bool ok = b.size() == sizeof(Paquet) && b.read((uint8_t *)k.get(), sizeof(Paquet)) == (int)sizeof(Paquet); b.close();
    if (ok && k->magie == 0x43485231 && k->taille == sizeof(Paquet) && k->somme == somme(*k) && k->r.version == e.r.version && valide(k->p) && valide(k->c)) { e.r = k->r; e.p = k->p; e.c = k->c; return true; }
  }
  return false;
}
