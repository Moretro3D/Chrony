// Dessine l'animation sur PC, 24 images par seconde, et l'ecrit sur la sortie (RGB565, 1024 x 600)
#include "dessin.h"
#include <cstdio>
#include <vector>
static std::vector<uint16_t> a(1024 * 600), b(1024 * 600), w(ACCUEIL_TRAVAIL / 2); static uint16_t *fb[2] = {a.data(), b.data()}; static int c = 1, n = 0;
int main() {
  accueil({[] { return (uint32_t)(n * 1000L / 24); }, [] { return fb[c]; }, [] { fwrite(fb[c], 2, 1024 * 600, stdout); c ^= 1; n++; }, [](void (*f)(void *, int), void *p) { f(p, 0); f(p, 1); }, [] { return false; }}, w.data());
}
