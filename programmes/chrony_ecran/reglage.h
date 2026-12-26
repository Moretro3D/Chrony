// Lanceurs et carnet : chaque serie est gardee avec tout ce qu'il faut pour refaire le meme reglage
#pragma once
#include <stdint.h>
#define MAX_NOTES    80
#define MAX_LANCEURS 6
#define TIRS_MIN     5              // en dessous, la serie est gardee mais ne sert pas au calcul
#include "catalogue.h"
struct Canon { uint8_t marque, modele, demiPouces, reste; uint16_t interieur, reste2; };   // interieur en milliemes de pouce, 0 = inconnu
inline bool memeCanon(const Canon &a, const Canon &b) { return a.marque == b.marque && a.modele == b.modele && a.demiPouces == b.demiPouces && a.interieur == b.interieur; }
struct Lanceur { char nom[20]; uint8_t marque, modele, perso, cal; Canon canon; uint8_t co2, reste; int16_t vis; float vise; float masse[3]; };
struct Parc { uint32_t version = 1; uint8_t nb = 1, actif = 0, reste[2] = {0, 0}; Lanceur l[MAX_LANCEURS] = {}; };
enum { VALIDE = 1, SUR_CARTE = 2 };       // Note.etat
struct Note {                       // vitesses en m/s, sans la correction
  uint32_t date;                    // secondes, 0 = date inconnue
  float moy, ecart, mini, maxi;
  uint16_t n, limite, masse, P;     // masse en centiemes de gramme
  int16_t vis, T10;                 // temperature en dixiemes
  Canon canon;
  uint8_t lanceur, cal, co2, tirs, hors, meteo, H, etat;
};
struct Carnet { uint32_t version = 1; uint16_t nb = 0, reste = 0; Note notes[MAX_NOTES] = {}; };   // la plus recente en premier
struct Etat;
struct Conseil {
  int  n;                     // series utiles
  bool visSue, tempSue;       // effet connu
  float parCran, parDegre;    // m/s
  bool prevu; float ici;      // vitesse prevue avec le reglage actuel et l'air actuel
  bool propose; int vis; float la;   // reglage propose et vitesse prevue
  enum Etape { SERIES, VIS, MELANGE, FLOU, METEO, LOIN, BON, MODIFIE } etape;
};
void    lanceurNeuf(Lanceur &l, int numero);
bool    ajouteLanceur(Etat &e);
void    supprimeLanceur(Etat &e, int i);       // et ses series
void    choisitLanceur(Etat &e, int i);
void    reprend(Etat &e, int note);            // remet le lanceur comme pour cette serie
void    noteSerie(Etat &e);                    // range la serie en cours dans le carnet
bool    peutValider(const Etat &e);            // serie en cours : 5 tirs, aucun au-dessus de la limite
void    valideSerie(Etat &e);
void    valideNote(Etat &e, int i, bool oui);
// Cherche dans les reglages valides celui qui ressemble le plus : meme lanceur, meme canon, meme bille, temperature proche
struct Ressemble { enum Quoi { RIEN, PAREIL, BOUGE, AUTRE_VIS } quoi; int note; float ecart; };
Ressemble cherche(const Etat &e);
void    retireNote(Etat &e, int i);
int     notesDe(const Etat &e, int lanceur);
int     noteNumero(const Etat &e, int lanceur, int k);   // indice de la k-ieme note de ce lanceur, -1 si aucune
bool    valide(const Parc &p);
bool    valide(const Carnet &c);
float   cible(const Etat &e, const Lanceur &l);          // m/s, jamais au-dessus de 97 % de la limite
Conseil conseille(const Etat &e);
struct Jour { int j, m, a, h; };
Jour     enJour(uint32_t t);
uint32_t enDate(Jour d);                       // corrige le 31 avril en 30 avril
