// Etat du chrony, partage entre l'interface et le materiel
#pragma once
#include <stdint.h>
#include "reglage.h"
#define MAX_TIRS   200
#define MS2FPS     3.28084f

struct Tir   { float v; uint32_t t; };                    // m/s en sortie de canon, ms

struct Reglages {                    // garde en memoire quand on eteint
  uint32_t version = 3;
  bool  sombre = false, metres = false;
  float limite = 300;                // fps
  float correction = 0;              // %
  uint16_t serie = 1;
  uint32_t vueLe = 1798243200;       // derniere date connue, pour la regler plus vite
};

struct Etat {
  Reglages r;
  Parc  p; Carnet c;
  Lanceur &l() { return p.l[p.actif]; }
  const Lanceur &l() const { return p.l[p.actif]; }
  uint32_t maintenant = 0;           // date et heure locales, 0 = pas reglees
  Etat() { lanceurNeuf(p.l[0], 1); }
  Tir   tirs[MAX_TIRS]; int nb = 0;
  int   page = 0, choisi = -1;
  uint32_t dernier = 0;              // horloge de l'ecran au dernier tir recu
  bool  douteuse = false;            // le dernier tir n'est pas fiable
  bool  radar = false;               // le radar repond
  bool  meteo = false; float T = 12, H = 68, P = 1013;
  bool  batterie = false, charge = false, pleine = false; int bat = 0;
  bool  memoireKo = false;           // le dernier enregistrement a echoue
  uint8_t carte = 0;                 // carte SD : 0 absente, 1 ok, 2 erreur
  bool  eteint = false;              // ecran de charge
};

float vitesse(const Etat &e, int i);        // avec correction
bool  trop(const Etat &e, float v);
bool  limiteProche(const Etat &e, float v);
float joules(const Etat &e, float v);
float cadence(const Etat &e);
float densite(const Etat &e);
float vitesseA(const Etat &e, float v, float metres);
struct Stat { int n, hors; float moy, mini, maxi, ecart; };
Stat  stats(const Etat &e);
void  ajouteTir(Etat &e, float v, uint32_t t);
void  nouvelleSerie(Etat &e);
void  supprimeTir(Etat &e, int i);
