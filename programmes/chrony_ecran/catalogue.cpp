#include "catalogue.h"
#include <stdio.h>
#define M(n) n, sizeof(n) / sizeof(n[0])
#define L(x, ...) static const char *const x[] = {__VA_ARGS__};
L(luxe, "Luxe", "Luxe 1.5", "Luxe 2.0", "Luxe 2.0 OLED", "Luxe ICE", "Luxe X", "Luxe TM40", "Luxe IDOL", "Luxe AIRE")
L(eclipse, "CS1", "CS2", "CS2 Pro", "CS3", "CS3 Pro", "Geo 4", "Geo R5", "LV1.6", "LV2", "Gtek 170R", "Gtek 180R", "Etha 2", "Etha 3", "Etha 3M", "EMEK 100", "EMF100", "EMF200")
L(dye, "DM14", "DM15", "M2", "M3s", "M3+", "DSR", "DSR+", "DSR Pro", "Rize", "Rize CZR", "Rize MaXXed", "MXR", "DAM")
L(empire, "Mini", "Mini GS", "Axe", "Axe 2.0", "Axe Pro", "Vanquish", "Syx")
L(hk, "SABR", "VCOM Ripper", "T-Rex")
L(field, "Force", "Force V2")
L(shocker, "RSX", "XLS", "AMP", "ERA", "CVO")
L(macdev, "Prime", "Prime XTS", "XDR", "GT2", "Clone")
L(tippmann, "98 Custom", "A-5", "X7", "X7 Phenom", "Cronus", "Gryphon", "Stormer", "TMC", "TCR", "FT-12")
L(spyder, "Victor", "Fenix", "Xtra", "Hammer", "MR100")
L(gog, "eNMEy", "eNMEy Pro", "eNVy", "eXTCy")
L(azodin, "Kaos", "Kaos 3", "Blitz", "Zenith")
L(bt, "BT-4 Combat", "BT-4 Delta", "TM-7", "TM-15", "Omega")
L(first, "T15", "FSC", "T8.1", "T9.1")
L(boblong, "Intimidator", "G6R", "Insight", "Defiant")
const Marque LANCEURS[] = {{"DLX", M(luxe)}, {"Planet Eclipse", M(eclipse)}, {"Dye", M(dye)}, {"Empire / Invert", M(empire)}, {"HK Army", M(hk)}, {"Field One", M(field)}, {"Shocker", M(shocker)}, {"MacDev", M(macdev)},
  {"Tippmann", M(tippmann)}, {"Spyder", M(spyder)}, {"GOG", M(gog)}, {"Azodin", M(azodin)}, {"BT", M(bt)}, {"First Strike", M(first)}, {"Bob Long", M(boblong)}};
const int NB_LANCEURS = sizeof(LANCEURS) / sizeof(LANCEURS[0]);
L(cfreak, "Freak", "Freak XL", "Freak XL 2.0", "Freak carbone", "All American")
L(cdead, "Fibur-X", "Fibur-X8", "hAir", "Null")
L(cdye, "Ultralite", "UL-I", "UL-S", "Boomstick", "CF")
L(cecl, "Shaft 4", "Shaft 5", "Shaft FL", "Shaft S63", "S63 Pro")
L(chk, "LAZR", "XV", "Nova", "Hex PWR")
L(cinf, "Silencio", "Silencio FXL", "Silencio PWR")
L(cemp, "Super Freak", "Driver XX")
L(clap, "BigShot", "AutoSpirit")
L(ctip, "Flatline", "Standard")
const Marque CANONS[] = {{"Origine", nullptr, 0}, {"Freak / GOG", M(cfreak)}, {"Deadlywind", M(cdead)}, {"Dye", M(cdye)}, {"Planet Eclipse", M(cecl)}, {"HK Army", M(chk)}, {"Infamous", M(cinf)}, {"Empire", M(cemp)},
  {"Lapco", M(clap)}, {"Tippmann", M(ctip)}, {"CP", nullptr, 0}, {"J&J", nullptr, 0}, {"Carmatech", nullptr, 0}, {"Hammerhead", nullptr, 0}};
const int NB_CANONS = sizeof(CANONS) / sizeof(CANONS[0]);
const char *nomMarque(bool c, int m) { return m >= 0 && m < (c ? NB_CANONS : NB_LANCEURS) ? (c ? CANONS : LANCEURS)[m].nom : ""; }
const char *nomModele(bool c, int m, int k) { if (!*nomMarque(c, m)) return ""; const Marque &q = (c ? CANONS : LANCEURS)[m]; return k >= 0 && k < q.nb ? q.modeles[k] : ""; }
void nomComplet(char *t, int n, bool c, int m, int k) { const char *a = nomMarque(c, m), *b = nomModele(c, m, k); snprintf(t, n, "%s%s%s", *a ? a : "Autre", *b ? " " : "", b); }
