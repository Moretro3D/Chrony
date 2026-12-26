// Marques et modeles. Les series gardent les numeros : ajouter a la fin de chaque liste, ne jamais deplacer.
#pragma once
#include <stdint.h>
#define AUTRE 255
struct Marque { const char *nom; const char *const *modeles; uint8_t nb; };
extern const Marque LANCEURS[]; extern const int NB_LANCEURS;
extern const Marque CANONS[];   extern const int NB_CANONS;
const char *nomMarque(bool canon, int marque);              // "" si pas choisi
const char *nomModele(bool canon, int marque, int modele);  // "" si pas choisi ou autre
void nomComplet(char *t, int n, bool canon, int marque, int modele);
