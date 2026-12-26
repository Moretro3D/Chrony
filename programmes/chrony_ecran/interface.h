#pragma once
#include "lvgl.h"
#include "etat.h"
void interfaceDebut(Etat *e, void (*change)(), void (*eteindre)(), void (*regleDate)(uint32_t), void (*carte)());
void interfaceDessine();     // a appeler apres chaque changement d'etat
