// Copie sur carte SD, dans le dossier /chrony :
//   series.csv    toutes les series, une ligne ajoutee a chaque fois, a ouvrir avec un tableur
//   valides.csv   les reglages valides
//   sauve.bin     copie complete, relue toute seule si la memoire du chrony est vide
#pragma once
#include <FS.h>
#include "etat.h"
bool carteEcrit(fs::FS &f, Etat &e);
bool carteLit(fs::FS &f, Etat &e);      // vrai si une sauvegarde a ete reprise
