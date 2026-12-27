// Animation de demarrage : une rafale de fines billes de peinture font apparaitre le logo
#pragma once
#include <stdint.h>
struct AccueilSortie {
  uint32_t (*ms)();                 // horloge
  uint16_t *(*tampon)();            // image cachee, 1024 x 600
  void (*montre)();                 // affiche l'image cachee, puis echange les deux
  void (*deux)(void (*f)(void *, int), void *a);   // execute f(a, 0) et f(a, 1), ensemble si possible, et attend la fin
  bool (*passe)();                  // vrai pour sauter l'animation
};
static const int ACCUEIL_TRAVAIL = 760000;   // octets de memoire de travail
void accueil(const AccueilSortie &s, uint16_t *travail);
