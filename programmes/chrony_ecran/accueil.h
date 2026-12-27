// Animation de demarrage : une rafale de fines billes de peinture font apparaitre le logo
#pragma once
#include <stdint.h>
struct AccueilSortie {
  uint16_t *(*tampon)();            // image cachee, 1024 x 600
  void (*montre)();                 // affiche l'image cachee au prochain rafraichissement, puis echange les deux
  bool (*passe)();                  // vrai pour sauter l'animation
};
uint32_t accueilTravail();                                  // octets de memoire de travail
bool accueil(const AccueilSortie &s, uint16_t *travail);    // faux si les images sont abimees
