// Interface du chrony, 1024 x 600, LVGL 8
#include "interface.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
LV_FONT_DECLARE(f280) LV_FONT_DECLARE(f60) LV_FONT_DECLARE(f44) LV_FONT_DECLARE(f22) LV_FONT_DECLARE(f19)
LV_IMG_DECLARE(ic_tir) LV_IMG_DECLARE(ic_series) LV_IMG_DECLARE(ic_bille) LV_IMG_DECLARE(ic_meteo) LV_IMG_DECLARE(ic_reglages) LV_IMG_DECLARE(ic_eclair) LV_IMG_DECLARE(im_tache)

static Etat *E; static void (*fChange)(), (*fEteindre)(), (*fDate)(uint32_t), (*fCarte)();
static lv_obj_t *racine, *age; static int feuille = 0, fiche = 0, serie = -1; static bool sur = false, maj = true; static char saisie[20];
static bool chCanon = false; static int chMarque = 0;
#define C(x) lv_color_hex(x)
// La dalle affiche 24 images par seconde : une grande surface dont un canal vaut 16 a 110 environ scintille.
// Les grands fonds sombres restent donc entre 0 et 12 et se separent par des traits fins ; textes et petits dessins sont libres.
static const uint32_t ENCRE = 0x080408, VERT = 0x2FD06B, JAUNE = 0xFFD21F, ROUGE = 0xC90F35;
static uint32_t cFond, cTexte, cDoux, cPanneau, cTrait;

enum Page { P_TIR, P_SERIES, P_BILLE, P_METEO, P_REGLAGES, P_AIDE, P_CARNET, P_DETAIL, P_LANCEURS, P_FICHE, P_NOM, P_DATE, P_MARQUE, P_MODELE, P_CANON };
enum Action { A_PAGE, A_NEUVE, A_CHOISIR, A_SUPPR, A_CAL, A_MASSE, A_LIMITE, A_UNITE, A_MODE, A_CORR, A_ETEINDRE, A_VIS, A_VISE, A_RETIRER, A_FEUILLE, A_APPLIQUE,
              A_DETAIL, A_REPRENDRE, A_AJOUTER, A_FICHE, A_ACTIF, A_EFFACER, F_CAL, F_MASSE, F_GAZ, F_VISE, F_NOM, A_TOUCHE, D_JOUR, D_MOIS, D_AN, D_HEURE, A_VALIDER, A_VALNOTE, A_TROUVE, A_CARTE, C_CHOISIR, C_MARQUE, C_MODELE, C_LONG, C_INT, C_FICHE };
#define ACT(a, v) ((void *)(intptr_t)((a) * 1000 + (v) + 500))

// Une serie = un seul lanceur, un seul canon, un seul calibre, un seul reglage : tout changement la termine et la range
static void fini(const Lanceur &l) { if (&l == &E->l()) nouvelleSerie(*E); }
static void pese(Lanceur &l, int v) { float &m = l.masse[l.cal]; m = roundf((m + v * 0.05f) * 100) / 100; if (m < .3f) m = .3f; if (m > 5) m = 5; }
static void vise(Lanceur &l, int v) { float m = floorf(E->r.limite * .97f / 5) * 5, f = roundf(cible(*E, l) * MS2FPS / 5 + v - (v < 0 ? -.49f : .49f)) * 5; l.vise = f < 150 ? 150 : f > m ? m : f; }
static void date(int dj, int dm, int da, int dh) {
  Jour d = enJour(E->maintenant ? E->maintenant : E->r.vueLe); if (!E->maintenant && !(dj | dm | da | dh)) { if (fDate) fDate(enDate(d)); return; }
  d.m += dm; if (d.m > 12) d.m = 1; if (d.m < 1) d.m = 12; d.a += da; if (d.a < 2026) d.a = 2026; if (d.a > 2099) d.a = 2099; d.h = (d.h + dh + 24) % 24;
  uint32_t t = enDate(d); if (dj) { t += dj * 86400; if (t < 1767312000u) t = 1767312000u; } if (fDate) fDate(t);
}
static void touche(int v) {
  int n = strlen(saisie);
  if (v == 1) maj = !maj;
  else if (v == 8) { if (n) saisie[n - 1] = 0; maj = strlen(saisie) == 0; }
  else if (n < 14) { saisie[n] = v; saisie[n + 1] = 0; maj = v == ' '; }
}
static void choisi(Lanceur &f, int marque, int modele) {
  if (chCanon) { if (f.canon.marque != marque || f.canon.modele != modele) { fini(f); f.canon.marque = marque; f.canon.modele = modele; f.canon.interieur = 0; } E->page = P_CANON; return; }
  f.marque = marque; f.modele = modele; E->page = P_FICHE;
  if (!f.perso && marque != AUTRE) { const char *n = nomModele(false, marque, modele); snprintf(f.nom, sizeof(f.nom), "%s", *n ? n : nomMarque(false, marque)); }
}
static void clic(lv_event_t *ev) {
  int k = (int)(intptr_t)lv_event_get_user_data(ev), a = k / 1000, v = k % 1000 - 500;
  Reglages &r = E->r; Lanceur &l = E->l(), &f = E->p.l[fiche < E->p.nb ? fiche : 0]; bool etaitSur = sur; sur = false;
  switch (a) {
    case A_PAGE: E->page = v; E->choisi = -1; if (v < P_AIDE) feuille = 0; if (v == P_DATE && !E->maintenant) date(0, 0, 0, 0); break;
    case A_NEUVE: nouvelleSerie(*E); break;
    case A_CHOISIR: E->choisi = E->choisi == v ? -1 : v; break;
    case A_SUPPR: supprimeTir(*E, E->choisi); break;
    case A_CAL: if (l.cal != v) { fini(l); l.cal = v; } break;
    case A_MASSE: pese(l, v); break;
    case A_LIMITE: r.limite += v * 5; if (r.limite < 150) r.limite = 150; if (r.limite > 330) r.limite = 330; break;
    case A_UNITE: r.metres = v; break;
    case A_MODE: r.sombre = v; break;
    case A_CORR: r.correction = roundf((r.correction + v * 0.1f) * 10) / 10; if (r.correction > 10) r.correction = 10; if (r.correction < -10) r.correction = -10; break;
    case A_VIS: if (l.vis + v >= -99 && l.vis + v <= 99) { fini(l); l.vis += v; } break;
    case A_APPLIQUE: fini(l); l.vis = v; break;
    case A_VISE: vise(l, v); break;
    case A_FEUILLE: feuille += v; break;
    case A_DETAIL: serie = v; E->page = P_DETAIL; break;
    case A_RETIRER: if (!etaitSur) { sur = true; break; } retireNote(*E, serie); serie = -1; feuille = 0; E->page = P_CARNET; break;
    case A_VALIDER: valideSerie(*E); break;
    case A_VALNOTE: valideNote(*E, serie, v); break;
    case A_TROUVE: reprend(*E, v); break;
    case A_CARTE: if (fCarte) fCarte(); return;
    case A_REPRENDRE: reprend(*E, serie); E->page = P_AIDE; break;
    case A_AJOUTER: if (ajouteLanceur(*E)) { fiche = E->p.nb - 1; E->page = P_FICHE; } break;
    case A_FICHE: fiche = v; E->page = P_FICHE; break;
    case A_ACTIF: choisitLanceur(*E, fiche); break;
    case A_EFFACER: if (!etaitSur) { sur = true; break; } supprimeLanceur(*E, fiche); fiche = 0; feuille = 0; E->page = P_LANCEURS; break;
    case C_CHOISIR: chCanon = v; E->page = P_MARQUE; break;
    case C_MARQUE: chMarque = v; if (v < 0 || !(chCanon ? CANONS : LANCEURS)[v].nb) choisi(f, v < 0 ? AUTRE : v, AUTRE); else E->page = P_MODELE; break;
    case C_MODELE: choisi(f, chMarque, v < 0 ? AUTRE : v); break;
    case C_LONG: { int n = f.canon.demiPouces + v; if (n >= 6 && n <= 44) { fini(f); f.canon.demiPouces = n; } break; }
    case C_INT: { int n = f.canon.interieur ? f.canon.interieur + v : v > 0 ? 680 : 0; if (n && (n < 670 || n > 705)) n = 0; if (n != f.canon.interieur) { fini(f); f.canon.interieur = n; } break; }
    case C_FICHE: fiche = E->p.actif; E->page = P_CANON; break;
    case F_CAL: if (f.cal != v) { fini(f); f.cal = v; } break;
    case F_MASSE: pese(f, v); break;
    case F_GAZ: if (f.co2 != v) { fini(f); f.co2 = v; } break;
    case F_VISE: vise(f, v); break;
    case F_NOM: if (v) { while (*saisie && saisie[strlen(saisie) - 1] == ' ') saisie[strlen(saisie) - 1] = 0; if (*saisie) { strcpy(f.nom, saisie); f.perso = 1; } E->page = P_FICHE; } else { saisie[0] = 0; maj = true; E->page = P_NOM; } break;
    case A_TOUCHE: touche(v); return;
    case D_JOUR: date(v, 0, 0, 0); break;
    case D_MOIS: date(0, v, 0, 0); break;
    case D_AN: date(0, 0, v, 0); break;
    case D_HEURE: date(0, 0, 0, v); break;
    case A_ETEINDRE: if (fEteindre) fEteindre(); return;
  }
  if (fChange) fChange();
}
// La page est reconstruite apres l'evenement, jamais pendant
static void clicDiffere(void *p) { interfaceDessine(); (void)p; }
static void surClic(lv_event_t *ev) { clic(ev); lv_async_call(clicDiffere, NULL); }

static lv_obj_t *boite(lv_obj_t *p, int x, int y, int w, int h, uint32_t c, int r = 0) {
  lv_obj_t *o = lv_obj_create(p); lv_obj_remove_style_all(o); lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, C(c), 0); lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0); lv_obj_set_style_radius(o, r, 0);
  if (E->r.sombre && c == cPanneau) { lv_obj_set_style_outline_width(o, 2, 0); lv_obj_set_style_outline_pad(o, -2, 0); lv_obj_set_style_outline_color(o, C(cTrait), 0); }   // contour trace a l'interieur
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE); return o;
}
static void agit(lv_obj_t *o, void *a) { lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(o, surClic, LV_EVENT_CLICKED, a); lv_obj_set_style_opa(o, LV_OPA_70, LV_STATE_PRESSED); }
static lv_obj_t *txt(lv_obj_t *p, const lv_font_t *f, uint32_t c, const char *s, lv_align_t al, int x, int y) {
  lv_obj_t *l = lv_label_create(p); lv_obj_set_style_text_font(l, f, 0); lv_obj_set_style_text_color(l, C(c), 0); lv_label_set_text(l, s); lv_obj_align(l, al, x, y); return l;
}
static void virgule(char *b) { for (; *b; b++) if (*b == '.') *b = ','; }
static const char *nb(float v, int d) { static char t[8][24]; static int i; i = (i + 1) & 7; snprintf(t[i], 24, "%.*f", d, v); virgule(t[i]); return t[i]; }
static const char *vit(float ms) { return E->r.metres ? nb(ms, 1) : nb(ms * MS2FPS, 0); }
static const char *unite() { return E->r.metres ? "m/s" : "fps"; }
static const char *CAL[3] = {".68", ".50", ".43"}; static const char *DIA[3] = {"17,3 mm", "12,7 mm", "10,9 mm"};

static lv_obj_t *bouton(lv_obj_t *p, int x, int y, int w, const char *t, void *a, bool on = false, int h = 56) {
  lv_obj_t *b = boite(p, x, y, w, h, on ? cTexte : cPanneau, 12); agit(b, a); txt(b, &f22, on ? cFond : cTexte, t, LV_ALIGN_CENTER, 0, 0); return b;
}
static void image(lv_obj_t *p, const lv_img_dsc_t *d, uint32_t c, lv_align_t al, int x, int y, lv_opa_t o = LV_OPA_COVER) {
  lv_obj_t *i = lv_img_create(p); lv_img_set_src(i, d); lv_obj_set_style_img_recolor(i, C(c), 0); lv_obj_set_style_img_recolor_opa(i, LV_OPA_COVER, 0); lv_obj_set_style_img_opa(i, o, 0); lv_obj_align(i, al, x, y);
}
static void pile(lv_obj_t *p, lv_align_t al, int x, int y, int w, int h, int e) {   // dessin de la batterie
  lv_obj_t *c = lv_obj_create(p); lv_obj_remove_style_all(c); lv_obj_set_size(c, w, h); lv_obj_align(c, al, x, y);
  lv_obj_set_style_border_width(c, e, 0); lv_obj_set_style_border_color(c, C(0xFFFFFF), 0); lv_obj_set_style_radius(c, h / 4, 0); lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  int m = (w - 4 * e) * E->bat / 100; if (m < 1) m = 1;
  boite(c, e, e, m, h - 4 * e, E->bat <= 15 && !E->charge ? 0xFF5A78 : VERT, h / 8);
  lv_obj_t *b = boite(p, 0, 0, e + 1, h / 3, 0xFFFFFF, 1); lv_obj_align_to(b, c, LV_ALIGN_OUT_RIGHT_MID, 1, 0);
}

static void menu() {
  static const lv_img_dsc_t *IC[5] = {&ic_tir, &ic_series, &ic_bille, &ic_meteo, &ic_reglages};
  static const char *NOM[5] = {"Tir", "Séries", "Bille", "Météo", "Réglages"};
  uint32_t fond = E->r.sombre ? cFond : ENCRE; lv_obj_t *m = boite(racine, 0, 0, 112, 600, fond); if (E->r.sombre) boite(m, 110, 0, 2, 600, cTrait);
  bool bat = E->batterie; int h = bat ? 98 : 110;
  for (int i = 0; i < 5; i++) {
    bool on = E->page == i || (i == 1 && E->page >= P_AIDE && E->page <= P_DETAIL) || (i == 4 && E->page >= P_LANCEURS); uint32_t bg = on ? (E->r.sombre ? cPanneau : 0xFFFFFF) : fond, c = on ? (E->r.sombre ? 0xFFFFFF : ENCRE) : 0xCFC8DB;
    lv_obj_t *b = boite(m, 8, 8 + i * (h + 6), 96, h, bg, 12); agit(b, ACT(A_PAGE, i));
    image(b, IC[i], c, LV_ALIGN_CENTER, 0, -14); txt(b, &f19, c, NOM[i], LV_ALIGN_CENTER, 0, 22);
  }
  if (bat) {
    pile(m, LV_ALIGN_BOTTOM_MID, E->charge ? 8 : -2, -20, 62, 28, 3);
    if (E->charge) image(m, &ic_eclair, 0xFFE066, LV_ALIGN_BOTTOM_MID, -42, -25);
  }
}

static void ligne(lv_obj_t *p, int y, const char *n, const char *v) {
  txt(p, &f19, cDoux, n, LV_ALIGN_TOP_LEFT, 22, y + 48); txt(p, &f44, cTexte, v, LV_ALIGN_TOP_RIGHT, -22, y + 33); boite(p, 22, y + 120, 246, 2, cTrait);
}
// Age du dernier tir : si un tir n'est pas vu, on le remarque tout de suite
static void texteAge() {
  if (!age) return;
  uint32_t s = (lv_tick_get() - E->dernier) / 1000; char t[48];
  if (s < 2) snprintf(t, 48, "Tir %d, à l'instant", E->nb);
  else if (s < 60) snprintf(t, 48, "Tir %d, il y a %u s", E->nb, (unsigned)s);
  else snprintf(t, 48, "Tir %d, il y a %u min", E->nb, (unsigned)(s / 60));
  if (strcmp(t, lv_label_get_text(age))) lv_label_set_text(age, t);
}
static const char *quand(uint32_t t); static const char *signe(int v);
static void trouvaille(lv_obj_t *z) {
  Ressemble k = cherche(*E); if (k.quoi == Ressemble::RIEN) return;
  const Note &o = E->c.notes[k.note]; char a[80], b[96], jour[24]; bool bt = k.quoi == Ressemble::AUTRE_VIS; if (o.date) snprintf(jour, 24, "le %s", quand(o.date)); else snprintf(jour, 24, "la série %d", o.n);
  int d = E->r.metres ? 0 : (int)lroundf(fabsf(k.ecart) * MS2FPS); const char *ec = E->r.metres ? nb(fabsf(k.ecart), 1) : nb(d, 0), *sens = k.ecart > 0 ? "de plus" : "de moins";
  char air[24] = ""; if (o.meteo) snprintf(air, 24, ", %s °C, %d %%", nb(o.T10 / 10.0f, 0), o.H); const char *vm = vit(o.moy * (1 + E->r.correction / 100));
  if (bt) { snprintf(a, 80, "Réglage qui ressemble : vis sur %s", signe(o.vis)); snprintf(b, 96, "%s : %s %s%s", quand(o.date), vm, unite(), air); if (!o.date) snprintf(b, 96, "Série %d : %s %s%s", o.n, vm, unite(), air); }
  else if (k.quoi == Ressemble::PAREIL) { snprintf(a, 80, "Réglage retrouvé, garde la vis sur %s", signe(o.vis)); snprintf(b, 96, "Comme %s : %s %s%s", jour, vm, unite(), air); }
  else { snprintf(a, 80, "%s %s %s que d'habitude", ec, unite(), sens); snprintf(b, 96, "Même réglage que %s : vérifie vis et billes", jour); }
  lv_obj_t *c = boite(z, 28, 76, 566, 74, E->r.sombre ? cPanneau : ENCRE, 12); txt(c, &f22, 0xFFFFFF, a, LV_ALIGN_TOP_LEFT, 16, 8); txt(c, &f19, 0xD6CFE2, b, LV_ALIGN_TOP_LEFT, 16, 40);
  if (bt) { lv_obj_t *o2 = boite(c, 442, 10, 114, 54, 0xFFE066, 10); agit(o2, ACT(A_TROUVE, k.note)); txt(o2, &f22, ENCRE, "C'est fait", LV_ALIGN_CENTER, 0, 0); }
}
static void pageTir(lv_obj_t *p) {
  bool tir = E->nb > 0 && !E->douteuse, attente = !E->radar; float v = tir ? vitesse(*E, E->nb - 1) : 0;
  int etat = !tir || attente ? 0 : trop(*E, v) ? 3 : limiteProche(*E, v) ? 2 : 1;
  static const uint32_t CF[4] = {0xD6CFE2, VERT, JAUNE, ROUGE}; bool s = E->r.sombre;
  uint32_t fond = etat == 3 ? ROUGE : s ? cFond : CF[etat], enc = etat == 3 ? 0xFFFFFF : s ? (etat ? CF[etat] : 0xB9B1C7) : ENCRE, rail = etat == 3 ? 0xA00A29 : s ? cPanneau : (etat == 0 ? 0xB4ACC2 : etat == 1 ? 0x27AA57 : 0xD6AF12);
  lv_obj_t *z = boite(p, 0, 0, 622, 600, fond);
  if (etat && (!s || etat == 3)) image(z, &im_tache, 0xFFFFFF, LV_ALIGN_TOP_LEFT, 0, 0, s ? LV_OPA_10 : LV_OPA_20);
  if (s && etat != 3) boite(z, 620, 0, 2, 600, cTrait);
  const char *msg = attente ? "Radar non connecté" : E->douteuse ? "Mesure douteuse, recommence" : !etat ? "Prêt à tirer" : etat == 3 ? "Trop rapide, baisse le lanceur" : etat == 2 ? "Trop près de la limite" : "Sous la limite";
  txt(z, &f44, enc, msg, LV_ALIGN_TOP_LEFT, 28, 20);
  if (etat) trouvaille(z);
  lv_obj_t *g = txt(z, &f280, enc, etat ? vit(v) : "---", LV_ALIGN_TOP_LEFT, 22, 158);
  lv_obj_t *u = txt(z, &f60, enc, unite(), LV_ALIGN_TOP_LEFT, 0, 0); lv_obj_align_to(u, g, LV_ALIGN_OUT_RIGHT_BOTTOM, 12, -46);
  if (etat) { age = txt(z, &f22, enc, "", LV_ALIGN_TOP_LEFT, 28, 456); texteAge(); }
  lv_obj_t *b = boite(z, 28, 506, 566, 20, rail, 10); float mx = E->r.limite * 1.25f; int w = etat ? (int)(566 * fminf(1, v * MS2FPS / mx)) : 0;
  if (w > 20) boite(b, 0, 0, w, 20, enc, 10);
  boite(z, 28 + 566 * 4 / 5 - 5, 496, 11, 40, fond); boite(z, 28 + 566 * 4 / 5 - 2, 496, 5, 40, enc);
  char t[48]; snprintf(t, 48, "%s, bille %s", E->l().nom, CAL[E->l().cal]); txt(z, &f22, enc, t, LV_ALIGN_TOP_LEFT, 28, 548);
  snprintf(t, 48, "Limite %s %s", vit(E->r.limite / MS2FPS), unite()); txt(z, &f22, enc, t, LV_ALIGN_TOP_RIGHT, -28, 548);
  Stat q = stats(*E); float c = cadence(*E);
  if (etat) snprintf(t, 48, "%s J", nb(joules(*E, v), 1)); else snprintf(t, 48, "—");
  lv_obj_t *d = boite(p, 622, 0, 290, 600, cFond); ligne(d, 0, "Énergie", t);
  char n[24]; snprintf(n, 24, "Moyenne (%d)", q.n); ligne(d, 122, n, q.n ? vit(q.moy) : "—");
  if (c > 0) snprintf(t, 48, "%s b/s", nb(c, 1)); else snprintf(t, 48, "—"); ligne(d, 244, "Cadence", t);
  if (E->meteo) snprintf(t, 48, "%s °C, %s %%", nb(E->T, 0), nb(E->H, 0)); else snprintf(t, 48, "—"); ligne(d, 366, "Air", t);
  bouton(d, 22, 516, 246, "Nouvelle série", ACT(A_NEUVE, 0));
}

static void chiffre(lv_obj_t *p, int x, int y, const char *n, const char *v) { txt(p, &f19, cDoux, n, LV_ALIGN_TOP_LEFT, x, y); txt(p, &f44, cTexte, v, LV_ALIGN_TOP_LEFT, x, y + 24); }
static const char *quand(uint32_t t) { static char s[16]; if (!t) return "sans date"; Jour d = enJour(t); snprintf(s, 16, "%02d/%02d/%04d", d.j % 100, d.m % 100, d.a % 10000); return s; }
static void pageSeries(lv_obj_t *p) {
  char t[64]; snprintf(t, 64, "Série %d", E->r.serie); txt(p, &f22, cDoux, E->l().nom, LV_ALIGN_TOP_LEFT, 26, 76); txt(p, &f44, cTexte, t, LV_ALIGN_TOP_LEFT, 26, 22);
  if (E->choisi >= 0) { snprintf(t, 64, "Supprimer le tir %d", E->choisi + 1); bouton(p, 646, 22, 240, t, ACT(A_SUPPR, 0), true); } else bouton(p, 666, 22, 220, "Nouvelle série", ACT(A_NEUVE, 0));
  if (E->choisi < 0 && peutValider(*E)) bouton(p, 176, 22, 220, "Valider ce réglage", ACT(A_VALIDER, 0), true);
  bouton(p, 406, 22, 224, "Aide au réglage", ACT(A_PAGE, P_AIDE));
  Stat q = stats(*E); int bas = 318, haut = 200;
  if (!q.n) txt(p, &f22, cTexte, "Aucun tir dans cette série.", LV_ALIGN_TOP_LEFT, 26, 180);
  else {
    int n = q.n < 14 ? q.n : 14, o = q.n - n; float lo = E->r.limite * .8f, hi = E->r.limite * 1.06f;
    for (int i = 0; i < n; i++) { float f = vitesse(*E, i + o) * MS2FPS; if (f - 15 < lo) lo = f - 15; if (f + 8 > hi) hi = f + 8; }
    for (int i = 0; i < n; i++) {
      float v = vitesse(*E, i + o); int h = (int)((v * MS2FPS - lo) / (hi - lo) * haut); uint32_t c = trop(*E, v) ? ROUGE : limiteProche(*E, v) ? JAUNE : VERT;
      lv_obj_t *b = boite(p, 26 + i * 62, bas - h, 56, h, c, 5); agit(b, ACT(A_CHOISIR, i + o));
      if (E->choisi == i + o) { lv_obj_set_style_border_width(b, 5, 0); lv_obj_set_style_border_color(b, C(cTexte), 0); }
      txt(b, &f22, c == ROUGE ? 0xFFFFFF : ENCRE, vit(v), LV_ALIGN_TOP_MID, 0, 8);
    }
    int yl = bas - (int)((E->r.limite - lo) / (hi - lo) * haut);
    for (int x = 26; x < 886; x += 16) boite(p, x, yl, 9, 3, cTexte);
  }
  boite(p, 26, bas, 860, 3, cTexte);
  if (q.n) {
    chiffre(p, 26, 336, "Moyenne", vit(q.moy)); chiffre(p, 200, 336, "Mini", vit(q.mini)); chiffre(p, 374, 336, "Maxi", vit(q.maxi));
    chiffre(p, 548, 336, "Écart type", q.n > 1 ? nb(q.ecart * (E->r.metres ? 1 : MS2FPS), 1) : "—"); snprintf(t, 64, "%d / %d", q.hors, q.n); chiffre(p, 722, 336, "Hors limite", t);
  }
  for (int i = 0; i < 3; i++) {
    int j = noteNumero(*E, E->p.actif, i); if (j < 0) break; const Note &a = E->c.notes[j]; int y = 436 + i * 53; float g = 1 + E->r.correction / 100;
    lv_obj_t *b = boite(p, 14, y, 884, 49, cPanneau, 8); agit(b, ACT(A_DETAIL, j)); snprintf(t, 64, "Série %d", a.n); txt(b, &f22, cTexte, t, LV_ALIGN_LEFT_MID, 12, 0); snprintf(t, 64, "%s", quand(a.date)); txt(b, &f22, cDoux, t, LV_ALIGN_LEFT_MID, 150, 0);
    snprintf(t, 64, "%d tir%s", a.tirs, a.tirs > 1 ? "s" : ""); txt(b, &f22, cDoux, t, LV_ALIGN_LEFT_MID, 340, 0); snprintf(t, 64, "moy. %s", vit(a.moy * g)); txt(b, &f22, cDoux, t, LV_ALIGN_LEFT_MID, 500, 0); snprintf(t, 64, "maxi %s", vit(a.maxi * g)); txt(b, &f22, cDoux, t, LV_ALIGN_LEFT_MID, 700, 0);
  }
}
static void pas(lv_obj_t *p, int y, const char *v, int a, int d = 0) { bouton(p, 610 + d, y, 60, "−", ACT(a, -1)); lv_obj_t *l = txt(p, &f44, cTexte, v, LV_ALIGN_TOP_LEFT, 0, 0); lv_obj_set_width(l, 150); lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_pos(l, 673 + d, y + 4); bouton(p, 826 + d, y, 60, "+", ACT(a, 1)); }
static void pageBille(lv_obj_t *p) {
  static const int R[3] = {47, 35, 30}; char t[48];
  txt(p, &f44, cTexte, "Calibre de la bille", LV_ALIGN_TOP_LEFT, 26, 22);
  for (int i = 0; i < 3; i++) {
    bool on = E->l().cal == i; lv_obj_t *b = boite(p, 26 + i * 292, 92, 276, 222, on ? cTexte : cPanneau, 16); agit(b, ACT(A_CAL, i));
    lv_obj_t *c = boite(b, 0, 0, R[i] * 2, R[i] * 2, 0xFF7A1A, LV_RADIUS_CIRCLE); lv_obj_align(c, LV_ALIGN_CENTER, 0, -46); lv_obj_t *r = boite(c, R[i] / 2, R[i] / 3, R[i] / 2, R[i] / 4, 0xFFFFFF, LV_RADIUS_CIRCLE); lv_obj_clear_flag(r, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(c, LV_OBJ_FLAG_CLICKABLE);
    txt(b, &f44, on ? cFond : cTexte, CAL[i], LV_ALIGN_BOTTOM_MID, 0, -40); txt(b, &f19, on ? cFond : cDoux, DIA[i], LV_ALIGN_BOTTOM_MID, 0, -14);
  }
  txt(p, &f22, cTexte, "Masse d'une bille", LV_ALIGN_TOP_LEFT, 26, 346); txt(p, &f19, cDoux, "Pèse 10 billes et divise par 10", LV_ALIGN_TOP_LEFT, 26, 376);
  snprintf(t, 48, "%s g", nb(E->l().masse[E->l().cal], 2)); pas(p, 344, t, A_MASSE); boite(p, 26, 420, 860, 2, cTrait);
  float v = E->nb ? vitesse(*E, E->nb - 1) : E->r.limite / MS2FPS; snprintf(t, 48, "Énergie à %s %s", vit(v), unite()); txt(p, &f22, cTexte, t, LV_ALIGN_TOP_LEFT, 26, 458); snprintf(t, 48, "%s J", nb(joules(*E, v), 1)); txt(p, &f44, cTexte, t, LV_ALIGN_TOP_RIGHT, -26, 444);
}
static void pageMeteo(lv_obj_t *p) {
  char t[96]; txt(p, &f44, cTexte, "Météo du terrain", LV_ALIGN_TOP_LEFT, 26, 22); bool ok = E->meteo;
  if (!ok) { txt(p, &f22, cTexte, "Capteur météo non connecté.", LV_ALIGN_TOP_LEFT, 26, 110); return; }
  snprintf(t, 96, "%s °C", nb(E->T, 0)); chiffre(p, 26, 88, "Température", t); snprintf(t, 96, "%s %%", nb(E->H, 0)); chiffre(p, 246, 88, "Humidité", t);
  snprintf(t, 96, "%s hPa", nb(E->P, 0)); chiffre(p, 466, 88, "Pression", t); chiffre(p, 700, 88, "Air (kg/m³)", nb(densite(*E), 3));
  float v = E->nb ? stats(*E).moy : E->r.limite / MS2FPS; snprintf(t, 96, "Vitesse estimée en vol (%s)", unite()); txt(p, &f22, cTexte, t, LV_ALIGN_TOP_LEFT, 26, 196);
  for (int i = 0; i < 5; i++) { float w = vitesseA(*E, v, i * 10); int y = 244 + i * 54; snprintf(t, 96, "%d m", i * 10); txt(p, &f22, cTexte, t, LV_ALIGN_TOP_LEFT, 26, y + 4); boite(p, 100, y, (int)(260 * w / v), 38, E->r.sombre ? 0x8F78FF : 0x6B4DFF, 5); txt(p, &f22, cTexte, vit(w), LV_ALIGN_TOP_LEFT, 376, y + 4); }
  const char *a[4]; int n = 0;
  if (E->H > 65) a[n++] = "Air humide : les billes gonflent, garde-les fermées.";
  if (E->T < 10) a[n++] = "Froid : les billes cassent plus facilement.";
  if (E->l().co2 && E->T < 15) a[n++] = "CO2 par temps froid : vitesse instable, contrôle souvent.";
  if (E->T > 28) a[n++] = E->l().co2 ? "Chaleur et CO2 : la vitesse peut monter, recontrôle." : "Chaleur : les billes ramollissent, garde-les à l'ombre.";
  if (!n) a[n++] = "Bonnes conditions pour jouer.";
  for (int i = 0; i < n && i < 3; i++) { lv_obj_t *b = boite(p, 480, 200 + i * 98, 406, 86, 0xFFE066, 12); lv_obj_t *l = txt(b, &f22, ENCRE, a[i], LV_ALIGN_LEFT_MID, 18, 0); lv_obj_set_width(l, 372); lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP); }
  lv_obj_t *l = txt(p, &f19, cDoux, "La météo ne modifie pas la vitesse mesurée. Elle sert à estimer la perte de vitesse en vol.", LV_ALIGN_TOP_LEFT, 480, 520); lv_obj_set_width(l, 406);
}
static void reg(lv_obj_t *p, int y, const char *n) { txt(p, &f22, cTexte, n, LV_ALIGN_TOP_LEFT, 26, y + 15); boite(p, 26, y + 65, 860, 2, cTrait); }
static const char *pouces(const Canon &c) { static char t[16]; snprintf(t, 16, "%s", nb(c.demiPouces / 2.0f, c.demiPouces & 1)); return t; }
static const char *decrit(const Canon &c) {        // Deadlywind Fibur-X8, 14 pouces, .684
  static char t[80]; char n[40], i[16] = ""; nomComplet(n, 40, true, c.marque, c.modele); if (c.interieur) snprintf(i, 16, ", .%03d", c.interieur % 1000); snprintf(t, 80, "%s, %s pouces%s", c.marque ? n : "Canon d'origine", pouces(c), i); return t;
}
static const char *court(const Canon &c) { const char *m = nomModele(true, c.marque, c.modele), *n = nomMarque(true, c.marque); return *m ? m : *n ? n : "Autre"; }
static const char *signe(int v) { static char t[4][8]; static int i; i = (i + 1) & 3; snprintf(t[i], 8, "%s%d", v > 0 ? "+" : v < 0 ? "−" : "", v < 0 ? -v : v); return t[i]; }
static const char *effet(float ms) { static char t[2][32]; static int i; i ^= 1; const char *n = E->r.metres ? nb(fabsf(ms), 1) : nb(fabsf(ms) * MS2FPS, 0); snprintf(t[i], 32, "%s%s %s", ms < 0 ? "−" : "+", n, unite()); return t[i]; }
static void pageReglage(lv_obj_t *p) {
  Lanceur &c = E->l(); Conseil k = conseille(*E); char t[200], u[40]; bool air = E->meteo;
  txt(p, &f44, cTexte, "Aide au réglage", LV_ALIGN_TOP_LEFT, 26, 22); txt(p, &f22, cDoux, c.nom, LV_ALIGN_TOP_LEFT, 306, 40); bouton(p, 666, 22, 220, "Voir le carnet", ACT(A_PAGE, P_CARNET));
  txt(p, &f22, cTexte, "Canon", LV_ALIGN_TOP_LEFT, 26, 111);
  bouton(p, 182, 96, 704, decrit(c.canon), ACT(C_FICHE, 0));
  txt(p, &f22, cTexte, "Réglage du lanceur", LV_ALIGN_TOP_LEFT, 26, 168); txt(p, &f19, cDoux, "0 = ton repère, 1 cran = 1/8 de tour de vis", LV_ALIGN_TOP_LEFT, 26, 197); pas(p, 168, signe(c.vis), A_VIS);
  txt(p, &f22, cTexte, "Vitesse visée", LV_ALIGN_TOP_LEFT, 26, 240); snprintf(t, 64, "Limite %s %s, marge gardée", vit(E->r.limite / MS2FPS), unite()); txt(p, &f19, cDoux, t, LV_ALIGN_TOP_LEFT, 26, 269); pas(p, 240, vit(cible(*E, c)), A_VISE);
  bool agir = k.etape == Conseil::MODIFIE; const char *g = "", *d = t;
  switch (k.etape) {
    case Conseil::SERIES: g = "Pas encore assez de séries"; snprintf(t, 200, "%d série%s pour ce canon. Il en faut 3 ou 4, de %d tirs chacune, avec des réglages différents.", k.n, k.n > 1 ? "s" : "", TIRS_MIN); break;
    case Conseil::VIS: g = "Essaie un autre réglage"; d = "Tourne la vis d'un ou deux crans, note-le ici, puis refais une série de 5 tirs."; break;
    case Conseil::MELANGE: g = "Vis et température mélangées"; d = "Elles ont changé en même temps. Refais deux séries aujourd'hui avec deux réglages différents."; break;
    case Conseil::FLOU: g = "Effet de la vis pas clair"; d = "Les vitesses varient trop d'une série à l'autre. Refais des séries avec les mêmes billes."; break;
    case Conseil::METEO: g = "Température nouvelle"; snprintf(t, 200, "Aucune série proche de %s °C. Fais 5 tirs, je calcule ensuite.", nb(E->T, 0)); break;
    case Conseil::LOIN: g = "Trop loin des essais"; d = "Ce réglage sort de ce que tu as déjà tiré. Baisse le lanceur, puis contrôle par 5 tirs."; break;
    case Conseil::BON: snprintf(u, 40, "Garde le réglage %s", signe(c.vis)); g = u; snprintf(t, 200, "Environ %s %s prévus%s%s. Vérifie par 5 tirs.", vit(k.ici), unite(), air ? " à " : "", air ? nb(E->T, 0) : ""); if (air) { char *q = strstr(t, ". V"); if (q) snprintf(q, 40, " °C. Vérifie par 5 tirs."); } break;
    case Conseil::MODIFIE: snprintf(u, 40, "Passe de %s à %s", signe(c.vis), signe(k.vis)); g = u; snprintf(t, 200, "Prévu : %s %s maintenant, %s après. Tourne la vis, puis vérifie par 5 tirs.", vit(k.ici), unite(), vit(k.la)); break;
  }
  lv_obj_t *b = boite(p, 26, 312, 860, 126, 0xFFE066, 16); txt(b, &f44, ENCRE, g, LV_ALIGN_TOP_LEFT, 22, 6); lv_obj_t *l = txt(b, &f22, ENCRE, d, LV_ALIGN_TOP_LEFT, 22, 56); lv_obj_set_width(l, agir ? 600 : 816); lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  if (agir) { lv_obj_t *o = boite(b, 650, 35, 188, 56, ENCRE, 12); agit(o, ACT(A_APPLIQUE, k.vis)); txt(o, &f22, 0xFFFFFF, "C'est fait", LV_ALIGN_CENTER, 0, 0); }
  if (air) snprintf(u, 40, "%s °C, %s %%", nb(E->T, 0), nb(E->H, 0)); else snprintf(u, 40, "—");
  chiffre(p, 26, 452, "Air maintenant", u); chiffre(p, 270, 452, "Un cran de plus", k.visSue ? effet(k.parCran) : "—"); chiffre(p, 500, 452, "10 °C de plus", k.tempSue ? effet(k.parDegre * 10) : "—"); snprintf(t, 24, "%d", k.n); chiffre(p, 722, 452, "Séries utiles", t);
  txt(p, &f19, cDoux, "Ce sont des estimations. Changer le canon ou le réglage termine la série.", LV_ALIGN_TOP_LEFT, 26, 552);
  if (peutValider(*E)) bouton(p, 666, 534, 220, "Valider ce réglage", ACT(A_VALIDER, 0), true);
}
static void pageCarnet(lv_obj_t *p) {
  char t[64]; static const int X[8] = {26, 104, 240, 384, 484, 640, 752, 846}; static const char *H[8] = {"Série", "Date", "Canon", "Réglage", "Air", "Moyenne", "Écart", "Tirs"}; int n = notesDe(*E, E->p.actif);
  if (feuille * 8 >= n) feuille = 0;
  snprintf(t, 64, "Carnet de %s", E->l().nom); txt(p, &f44, cTexte, t, LV_ALIGN_TOP_LEFT, 26, 22); bouton(p, 666, 22, 220, "Aide au réglage", ACT(A_PAGE, P_AIDE));
  if (!n) { lv_obj_t *l = txt(p, &f22, cTexte, "Aucune série pour ce lanceur. Chaque série s'y range toute seule quand tu touches « Nouvelle série », quand tu changes un réglage ou quand tu éteins.", LV_ALIGN_TOP_LEFT, 26, 130); lv_obj_set_width(l, 820); lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP); return; }
  for (int i = 0; i < 8; i++) txt(p, &f19, cDoux, H[i], LV_ALIGN_TOP_LEFT, X[i], 94);
  float q = 1 + E->r.correction / 100;
  for (int i = 0; i < 8 && i + feuille * 8 < n; i++) {
    int j = noteNumero(*E, E->p.actif, i + feuille * 8); const Note &o = E->c.notes[j]; lv_obj_t *b = boite(p, 14, 122 + i * 51, 884, 48, cPanneau, 8); agit(b, ACT(A_DETAIL, j));
    auto w = [&](int k, const char *s) { txt(b, &f22, cTexte, s, LV_ALIGN_LEFT_MID, X[k] - 14, 0); };
    if (o.etat & VALIDE) boite(b, 0, 4, 7, 40, VERT, 3);
    snprintf(t, 64, "%d", o.n); w(0, t); w(1, o.date ? quand(o.date) : "—"); w(2, court(o.canon)); w(3, signe(o.vis)); if (o.meteo) snprintf(t, 64, "%s °C, %d %%", nb(o.T10 / 10.0f, 0), o.H); else snprintf(t, 64, "—"); w(4, t);
    snprintf(t, 64, "%s %s", vit(o.moy * q), unite()); w(5, t); w(6, nb(o.ecart * q * (E->r.metres ? 1 : MS2FPS), 1)); snprintf(t, 64, "%d", o.tirs); w(7, t);
  }
  snprintf(t, 64, "Touche une série pour la voir. Barre verte : réglage validé."); txt(p, &f19, cDoux, t, LV_ALIGN_TOP_LEFT, 26, 556);
  if (feuille) bouton(p, 566, 540, 150, "Récentes", ACT(A_FEUILLE, -1), false, 52);
  if ((feuille + 1) * 8 < n) bouton(p, 726, 540, 160, "Anciennes", ACT(A_FEUILLE, 1), false, 52);
}
static void pageDetail(lv_obj_t *p) {
  if (serie < 0 || serie >= E->c.nb) { E->page = P_CARNET; pageCarnet(p); return; }
  const Note &o = E->c.notes[serie]; char t[64]; float q = 1 + E->r.correction / 100, m = E->r.metres ? 1 : MS2FPS;
  snprintf(t, 64, "Série %d%s", o.n, o.etat & VALIDE ? ", réglage validé" : ""); txt(p, &f44, cTexte, t, LV_ALIGN_TOP_LEFT, 26, 22); bouton(p, 706, 22, 180, "Retour", ACT(A_PAGE, P_CARNET));
  if (o.date) { Jour d = enJour(o.date); snprintf(t, 64, "%s, le %s vers %d h", E->p.l[o.lanceur].nom, quand(o.date), d.h); } else snprintf(t, 64, "%s, sans date", E->p.l[o.lanceur].nom); txt(p, &f22, cDoux, t, LV_ALIGN_TOP_LEFT, 26, 78);
  snprintf(t, 64, "%s %s", vit(o.moy * q), unite()); chiffre(p, 26, 120, "Moyenne", t); chiffre(p, 250, 120, "Mini", vit(o.mini * q)); chiffre(p, 430, 120, "Maxi", vit(o.maxi * q)); chiffre(p, 610, 120, "Écart type", o.tirs > 1 ? nb(o.ecart * q * m, 1) : "—"); snprintf(t, 64, "%d / %d", o.hors, o.tirs); chiffre(p, 752, 120, "Hors limite", t);
  boite(p, 26, 208, 860, 2, cTrait);
  chiffre(p, 26, 222, "Canon", decrit(o.canon));
  chiffre(p, 26, 310, "Réglage", signe(o.vis)); snprintf(t, 64, "%s, %s g", CAL[o.cal % 3], nb(o.masse / 100.0f, 2)); chiffre(p, 250, 310, "Bille", t); chiffre(p, 500, 310, "Gaz", o.co2 ? "CO2" : "Air"); snprintf(t, 64, "%s %s", vit(o.limite / MS2FPS), unite()); chiffre(p, 700, 310, "Limite du jour", t);
  if (o.meteo) snprintf(t, 64, "%s °C", nb(o.T10 / 10.0f, 1)); else snprintf(t, 64, "—"); chiffre(p, 26, 398, "Température", t); if (o.meteo) snprintf(t, 64, "%d %%", o.H); chiffre(p, 250, 398, "Humidité", t); if (o.meteo) snprintf(t, 64, "%d hPa", o.P); chiffre(p, 500, 398, "Pression de l'air", t);
  bool ok = o.etat & VALIDE;
  bouton(p, 26, 488, 270, "Reprendre ce réglage", ACT(A_REPRENDRE, 0), true, 64); if (ok || (!o.hors && o.tirs >= TIRS_MIN)) bouton(p, 312, 488, 270, ok ? "Retirer des validés" : "Valider ce réglage", ACT(A_VALNOTE, !ok), false, 64); bouton(p, 598, 488, 288, sur ? "Touche encore" : "Effacer cette série", ACT(A_RETIRER, 0), false, 64);
  snprintf(t, 64, "Remets la vis sur %s, puis contrôle par 5 tirs.", signe(o.vis)); txt(p, &f19, cDoux, t, LV_ALIGN_TOP_LEFT, 26, 564);
}
static void pageLanceurs(lv_obj_t *p) {
  char t[96]; txt(p, &f44, cTexte, "Mes lanceurs", LV_ALIGN_TOP_LEFT, 26, 22); if (E->p.nb < MAX_LANCEURS) bouton(p, 666, 22, 220, "Ajouter", ACT(A_AJOUTER, 0));
  for (int i = 0; i < E->p.nb; i++) {
    const Lanceur &l = E->p.l[i]; bool on = i == E->p.actif; uint32_t f = on ? cFond : cTexte; lv_obj_t *b = boite(p, 14, 96 + i * 76, 884, 70, on ? cTexte : cPanneau, 12); agit(b, ACT(A_FICHE, i));
    int n = notesDe(*E, i); txt(b, &f44, f, l.nom, LV_ALIGN_LEFT_MID, 16, 0); snprintf(t, 96, "%s, réglage %s", court(l.canon), signe(l.vis)); txt(b, &f22, f, t, LV_ALIGN_LEFT_MID, 380, 0);
    if (on) snprintf(t, 96, "En service"); else snprintf(t, 96, "%d série%s", n, n > 1 ? "s" : ""); txt(b, &f22, f, t, LV_ALIGN_RIGHT_MID, -18, 0);
  }
  txt(p, &f19, cDoux, "Touche un lanceur pour ouvrir sa fiche.", LV_ALIGN_TOP_LEFT, 26, 560);
}
static void pageFiche(lv_obj_t *p) {
  if (fiche >= E->p.nb) fiche = 0;
  const Lanceur &l = E->p.l[fiche]; char t[64]; bool on = fiche == E->p.actif;
  txt(p, &f44, cTexte, l.nom, LV_ALIGN_TOP_LEFT, 26, 22); bouton(p, 496, 22, 200, "Changer le nom", ACT(F_NOM, 0)); bouton(p, 706, 22, 180, "Retour", ACT(A_PAGE, P_LANCEURS));
  reg(p, 92, "Lanceur"); if (l.marque == AUTRE) snprintf(t, 64, "Choisir la marque et le modèle"); else nomComplet(t, 64, false, l.marque, l.modele); bouton(p, 206, 92, 680, t, ACT(C_CHOISIR, 0));
  reg(p, 165, "Canon"); bouton(p, 206, 165, 680, decrit(l.canon), ACT(A_PAGE, P_CANON));
  reg(p, 238, "Bille"); for (int i = 0; i < 3; i++) bouton(p, 106 + i * 106, 238, 98, CAL[i], ACT(F_CAL, i), l.cal == i); txt(p, &f22, cTexte, "Masse d'une bille", LV_ALIGN_TOP_LEFT, 430, 253); snprintf(t, 48, "%s g", nb(l.masse[l.cal], 2)); pas(p, 238, t, F_MASSE);
  reg(p, 311, "Gaz"); bouton(p, 106, 311, 180, "Air comprimé", ACT(F_GAZ, 0), !l.co2); bouton(p, 294, 311, 90, "CO2", ACT(F_GAZ, 1), l.co2); txt(p, &f22, cTexte, "Vitesse visée", LV_ALIGN_TOP_LEFT, 430, 326); pas(p, 311, vit(cible(*E, l)), F_VISE);
  if (on) txt(p, &f22, cTexte, "C'est le lanceur en service.", LV_ALIGN_TOP_LEFT, 26, 420); else bouton(p, 26, 402, 420, "Utiliser ce lanceur", ACT(A_ACTIF, 0), true, 64);
  if (E->p.nb > 1) bouton(p, 466, 402, 420, sur ? "Touche encore pour effacer" : "Supprimer ce lanceur", ACT(A_EFFACER, 0), false, 64);
  int n = notesDe(*E, fiche); if (sur && n) snprintf(t, 64, "Ses %d séries seront effacées aussi.", n); else snprintf(t, 64, "%d série%s dans son carnet.", n, n > 1 ? "s" : ""); txt(p, &f22, cDoux, t, LV_ALIGN_TOP_LEFT, 26, 496);
}
static void pageCanon(lv_obj_t *p) {
  if (fiche >= E->p.nb) fiche = 0;
  const Lanceur &l = E->p.l[fiche]; const Canon &c = l.canon; char t[64];
  snprintf(t, 64, "Canon de %s", l.nom); txt(p, &f44, cTexte, t, LV_ALIGN_TOP_LEFT, 26, 22); if (fiche == E->p.actif) bouton(p, 456, 22, 220, "Aide au réglage", ACT(A_PAGE, P_AIDE)); bouton(p, 686, 22, 200, "Fiche", ACT(A_PAGE, P_FICHE));
  reg(p, 110, "Marque et modèle"); nomComplet(t, 64, true, c.marque, c.modele); bouton(p, 306, 110, 580, t, ACT(C_CHOISIR, 1));
  reg(p, 193, "Longueur, en pouces"); snprintf(t, 64, "soit %d mm", (int)lroundf(c.demiPouces * 12.7f)); txt(p, &f22, cDoux, t, LV_ALIGN_TOP_LEFT, 306, 208); pas(p, 193, pouces(c), C_LONG);
  reg(p, 276, "Diamètre intérieur ou insert"); if (c.interieur) snprintf(t, 64, ".%03d", c.interieur % 1000); else snprintf(t, 64, "—"); pas(p, 276, t, C_INT);
  lv_obj_t *n = txt(p, &f22, cDoux, "Le diamètre est gravé sur l'insert ou sur le canon. Laisse — si tu ne le connais pas.\n\nChaque canon, longueur et diamètre a ses propres séries : le calcul ne les mélange jamais.", LV_ALIGN_TOP_LEFT, 26, 372); lv_obj_set_width(n, 850); lv_label_set_long_mode(n, LV_LABEL_LONG_WRAP);
}
static void grille(lv_obj_t *p, int i, const char *n, void *a, bool on) { bouton(p, 26 + i % 4 * 217, 100 + i / 4 * 94, 209, n, a, on, 82); }
static void pageMarque(lv_obj_t *p) {
  if (fiche >= E->p.nb) fiche = 0;
  const Lanceur &l = E->p.l[fiche]; int m = chCanon ? l.canon.marque : l.marque, n = chCanon ? NB_CANONS : NB_LANCEURS;
  txt(p, &f44, cTexte, chCanon ? "Marque du canon" : "Marque du lanceur", LV_ALIGN_TOP_LEFT, 26, 22); bouton(p, 706, 22, 180, "Annuler", ACT(A_PAGE, chCanon ? P_CANON : P_FICHE));
  for (int i = 0; i < n; i++) grille(p, i, nomMarque(chCanon, i), ACT(C_MARQUE, i), m == i); grille(p, n, "Autre", ACT(C_MARQUE, -1), m == AUTRE);
  txt(p, &f19, cDoux, chCanon ? "Origine : le canon livré avec ton lanceur." : "Pas dans la liste ? Choisis Autre, puis écris son nom dans la fiche.", LV_ALIGN_TOP_LEFT, 26, 560);
}
static void pageModele(lv_obj_t *p) {
  if (fiche >= E->p.nb) fiche = 0;
  const Lanceur &l = E->p.l[fiche]; int n = (chCanon ? CANONS : LANCEURS)[chMarque].nb; bool ici = (chCanon ? l.canon.marque : l.marque) == chMarque; int k = chCanon ? l.canon.modele : l.modele;
  txt(p, &f44, cTexte, nomMarque(chCanon, chMarque), LV_ALIGN_TOP_LEFT, 26, 22); bouton(p, 706, 22, 180, "Retour", ACT(A_PAGE, P_MARQUE));
  for (int i = 0; i < n; i++) grille(p, i, nomModele(chCanon, chMarque, i), ACT(C_MODELE, i), ici && k == i); grille(p, n, "Autre modèle", ACT(C_MODELE, -1), ici && k == AUTRE);
}
static void pageNom(lv_obj_t *p) {
  static const char *R[4] = {"1234567890", "AZERTYUIOP", "QSDFGHJKLM", "WXCVBN-."}; char t[24];
  txt(p, &f44, cTexte, "Nom du lanceur", LV_ALIGN_TOP_LEFT, 26, 22); bouton(p, 706, 22, 180, "Annuler", ACT(A_PAGE, P_FICHE));
  lv_obj_t *z = boite(p, 26, 96, 860, 76, cPanneau, 12); snprintf(t, 24, "%s_", saisie); txt(z, &f44, cTexte, t, LV_ALIGN_LEFT_MID, 20, 0);
  for (int j = 0; j < 4; j++) for (int i = 0; R[j][i]; i++) { char c = R[j][i]; if (!maj && c >= 'A' && c <= 'Z') c += 32; char s[2] = {c, 0}; bouton(p, 26 + i * 87 + (j == 3 ? 87 : 0), 190 + j * 76, 78, s, ACT(A_TOUCHE, c), false, 68); }
  bouton(p, 26, 418, 78, "Maj", ACT(A_TOUCHE, 1), maj, 68); bouton(p, 809, 418, 78, "Suppr", ACT(A_TOUCHE, 8), false, 68);
  bouton(p, 26, 502, 500, "Espace", ACT(A_TOUCHE, ' '), false, 68); bouton(p, 546, 502, 340, "Valider", ACT(F_NOM, 1), true, 68);
}
static void pageDate(lv_obj_t *p) {
  static const char *M[12] = {"janv.", "févr.", "mars", "avril", "mai", "juin", "juil.", "août", "sept.", "oct.", "nov.", "déc."}; Jour d = enJour(E->maintenant ? E->maintenant : E->r.vueLe); char t[24];
  txt(p, &f44, cTexte, "Date et heure", LV_ALIGN_TOP_LEFT, 26, 22); bouton(p, 706, 22, 180, "Retour", ACT(A_PAGE, P_REGLAGES));
  reg(p, 110, "Jour"); snprintf(t, 24, "%d", d.j); pas(p, 110, t, D_JOUR); reg(p, 193, "Mois"); pas(p, 193, M[(d.m + 11) % 12], D_MOIS); reg(p, 276, "Année"); snprintf(t, 24, "%d", d.a); pas(p, 276, t, D_AN); reg(p, 359, "Heure"); snprintf(t, 24, "%d h", d.h); pas(p, 359, t, D_HEURE);
  lv_obj_t *l = txt(p, &f19, cDoux, "La date s'inscrit sur chaque série. L'horloge de la carte la garde. À vérifier si tu as débranché la batterie.", LV_ALIGN_TOP_LEFT, 26, 456); lv_obj_set_width(l, 820);
}
static void pageReglages(lv_obj_t *p) {
  char t[48]; Reglages &r = E->r; txt(p, &f44, cTexte, "Réglages", LV_ALIGN_TOP_LEFT, 26, 16); int y = 76;
  reg(p, y, "Mes lanceurs"); snprintf(t, 48, "%s", E->l().nom); txt(p, &f22, cDoux, t, LV_ALIGN_TOP_LEFT, 330, y + 15); bouton(p, 676, y, 210, "Paramétrer", ACT(A_PAGE, P_LANCEURS), true); y += 73;
  reg(p, y, "Limite du terrain"); snprintf(t, 48, "%s", vit(r.limite / MS2FPS)); pas(p, y, t, A_LIMITE); y += 73;
  reg(p, y, "Unité"); bouton(p, 676, y, 100, "fps", ACT(A_UNITE, 0), !r.metres); bouton(p, 786, y, 100, "m/s", ACT(A_UNITE, 1), r.metres); y += 73;
  reg(p, y, "Affichage"); bouton(p, 626, y, 120, "Clair", ACT(A_MODE, 0), !r.sombre); bouton(p, 756, y, 130, "Sombre", ACT(A_MODE, 1), r.sombre); y += 73;
  reg(p, y, "Date"); bouton(p, 676, y, 210, E->maintenant ? quand(E->maintenant) : "À régler", ACT(A_PAGE, P_DATE)); y += 73;
  reg(p, y, "Correction face au chrony de référence"); snprintf(t, 48, "%s%s %%", r.correction > 0 ? "+" : "", nb(r.correction, 1)); pas(p, y, t, A_CORR); y += 73;
  txt(p, &f19, E->memoireKo ? ROUGE : cDoux, E->memoireKo ? "Mémoire en défaut : les séries ne sont plus enregistrées" : "Version 0.9.4", LV_ALIGN_TOP_LEFT, 26, y + 4);
  txt(p, &f19, E->carte == 2 ? ROUGE : cDoux, E->carte == 1 ? "Carte SD : copie à chaque série" : E->carte ? "Carte SD : erreur, vérifie-la" : "Carte SD : absente, mémoire interne seule", LV_ALIGN_TOP_LEFT, 26, y + 32); bouton(p, 546, y, 170, "Lire la carte", ACT(A_CARTE, 0)); bouton(p, 726, y, 160, "Éteindre", ACT(A_ETEINDRE, 0));
}
static void ecranCharge() {
  boite(racine, 0, 0, 1024, 600, 0); if (!E->charge && !E->pleine) return; char t[48];
  txt(racine, &f60, 0xFFFFFF, E->pleine ? "Batterie pleine, débranche" : "Charge en cours", LV_ALIGN_TOP_MID, 0, 34);
  snprintf(t, 48, "%d", E->bat); lv_obj_t *g = txt(racine, &f280, 0xFFFFFF, t, LV_ALIGN_TOP_MID, -36, 128); lv_obj_t *u = txt(racine, &f60, 0xFFFFFF, "%", LV_ALIGN_TOP_LEFT, 0, 0); lv_obj_align_to(u, g, LV_ALIGN_OUT_RIGHT_BOTTOM, 14, -46);
  pile(racine, LV_ALIGN_TOP_MID, -4, 470, 300, 64, 5);
}
void interfaceDessine() {
  cFond = E->r.sombre ? 0x000000 : 0xFFFFFF; cTexte = E->r.sombre ? 0xF5F2FA : ENCRE; cDoux = E->r.sombre ? 0xB9B1C7 : 0x5C5568; cPanneau = E->r.sombre ? 0x080808 : 0xF1EEF5; cTrait = E->r.sombre ? 0x5C5568 : 0xF1EEF5;
  age = NULL; lv_obj_clean(racine);
  if (E->eteint) { ecranCharge(); return; }
  menu(); lv_obj_t *p = boite(racine, 112, 0, 912, 600, cFond);
  switch (E->page) {
    case P_TIR: pageTir(p); break; case P_SERIES: pageSeries(p); break; case P_BILLE: pageBille(p); break; case P_METEO: pageMeteo(p); break; case P_AIDE: pageReglage(p); break; case P_CARNET: pageCarnet(p); break;
    case P_DETAIL: pageDetail(p); break; case P_LANCEURS: pageLanceurs(p); break; case P_FICHE: pageFiche(p); break; case P_NOM: pageNom(p); break; case P_DATE: pageDate(p); break; case P_MARQUE: pageMarque(p); break; case P_MODELE: pageModele(p); break; case P_CANON: pageCanon(p); break; default: pageReglages(p);
  }
  if (E->batterie && E->bat <= 15 && !E->charge) { lv_obj_t *b = boite(p, E->page ? 246 : 28, E->page ? 536 : 398, 420, 50, 0xFFE066, 12); txt(b, &f22, ENCRE, "Batterie faible, pense à la recharger", LV_ALIGN_CENTER, 0, 0); }
}
void interfaceDebut(Etat *e, void (*c)(), void (*x)(), void (*d)(uint32_t), void (*k)()) { E = e; fCarte = k; fChange = c; fEteindre = x; fDate = d; racine = lv_scr_act(); lv_obj_clear_flag(racine, LV_OBJ_FLAG_SCROLLABLE); interfaceDessine(); lv_timer_create([](lv_timer_t *) { texteAge(); }, 500, NULL); }
