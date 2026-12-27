/*  Chrony paintball, programme de l'ecran
    Waveshare ESP32-S3-Touch-LCD-5B (1024 x 600). LVGL 8.4, coeur Arduino esp32 3.1.x
    Reglages : ESP32S3 Dev Module, Flash 16MB QIO 80MHz, PSRAM OPI, USB CDC On Boot active

    Bouton MARCHE : sur le bornier CAN, lu par GPIO16 (independant du lecteur de carte SD)
      VOUT - bouton - 100 ohms - CANH      CANH - 120 ohms - CANL      CANL - 100 ohms - GND
      relache : 0 V entre CANH et CANL, GPIO16 haut     appuye : 1,2 V au moins, GPIO16 bas
    Carte SD : lecteur de l'ecran, GPIO11, 12, 13, selection EXIO4      Horloge : PCF85063 (0x51)
    Radar : bornes RS485 A et B       Capteurs I2C : BME280 (0x76/0x77), INA219 (0x40)
    Relais du radar : DO0 */
#include <Wire.h>
#include <Preferences.h>
#include <sys/time.h>
#include <SPI.h>
#include <SD.h>
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_sleep.h"
#include "freertos/semphr.h"
#include "interface.h"
#include "accueil.h"
#include "carte.h"

const int  PIN_BOUTON = 16, PIN_CANTX = 15, RS_RX = 43, RS_TX = 44, PIN_TP_INT = 4;
const bool RELAIS_ACTIF_BAS = true;             // a confirmer sur la vraie carte
const float SHUNT = 0.1f;                       // INA219, en ohms
const uint32_t ARRET_AUTO = 15 * 60 * 1000UL;   // arret si rien ne se passe

static Etat e;
static Preferences memo;
static uint32_t aSauver = 0, dernierSigne = 0, dernierRadar = 0;
static bool aRedessiner = false, doigt = false;
RTC_DATA_ATTR static bool resteEteint = false;

// ---------- Carte d'extension CH422G ----------
enum { TP_RST = 1 << 1, RETRO = 1 << 2, LCD_RST = 1 << 3, SD_CS = 1 << 4 };
static uint8_t sorties = SD_CS, oc = 0x0F;
static bool ecrit(uint8_t a, uint8_t v) { Wire.beginTransmission(a); Wire.write(v); return Wire.endTransmission() == 0; }
static bool exio(uint8_t bits, bool on) { if (on) sorties |= bits; else sorties &= ~bits; return ecrit(0x38, sorties); }
static void relais(bool on) { if (on != RELAIS_ACTIF_BAS) oc |= 1; else oc &= ~1; ecrit(0x23, oc); }

// ---------- Ecran ----------
static esp_lcd_panel_handle_t dalle;
static SemaphoreHandle_t image;
static bool IRAM_ATTR finImage(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t *, void *) { BaseType_t r = pdFALSE; xSemaphoreGiveFromISR(image, &r); return r == pdTRUE; }
static void montre(void *px) {
  esp_lcd_panel_draw_bitmap(dalle, 0, 0, 1024, 600, px);
  xSemaphoreTake(image, 0); xSemaphoreTake(image, pdMS_TO_TICKS(100));   // attend que la dalle ait change d'image
}
static void envoie(lv_disp_drv_t *d, const lv_area_t *, lv_color_t *px) {
  if (lv_disp_flush_is_last(d)) montre(px);
  lv_disp_flush_ready(d);
}
static uint16_t *tampons[2]; static int cache = 1;
static bool demarreDalle() {
  image = xSemaphoreCreateBinary();
  esp_lcd_rgb_panel_config_t c = {};
  c.clk_src = LCD_CLK_SRC_DEFAULT;
  c.timings.pclk_hz = 21000000; c.timings.h_res = 1024; c.timings.v_res = 600;
  c.timings.hsync_pulse_width = 24; c.timings.hsync_back_porch = 160; c.timings.hsync_front_porch = 160;
  c.timings.vsync_pulse_width = 2; c.timings.vsync_back_porch = 23; c.timings.vsync_front_porch = 12;
  c.timings.flags.pclk_active_neg = 1;
  c.data_width = 16; c.bits_per_pixel = 16; c.num_fbs = 2; c.bounce_buffer_size_px = 1024 * 10; c.psram_trans_align = 64;
  c.hsync_gpio_num = 46; c.vsync_gpio_num = 3; c.de_gpio_num = 5; c.pclk_gpio_num = 7; c.disp_gpio_num = -1;
  static const int D[16] = {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40};
  for (int i = 0; i < 16; i++) c.data_gpio_nums[i] = D[i];
  c.flags.fb_in_psram = 1;
  if (esp_lcd_new_rgb_panel(&c, &dalle) != ESP_OK) return false;
  esp_lcd_rgb_panel_event_callbacks_t cb = {}; cb.on_bounce_frame_finish = finImage;
  esp_lcd_rgb_panel_register_event_callbacks(dalle, &cb, NULL);
  if (esp_lcd_panel_reset(dalle) != ESP_OK || esp_lcd_panel_init(dalle) != ESP_OK) return false;
  void *a, *b; if (esp_lcd_rgb_panel_get_frame_buffer(dalle, 2, &a, &b) != ESP_OK) return false;
  tampons[0] = (uint16_t *)a; tampons[1] = (uint16_t *)b;
  static lv_disp_draw_buf_t t; lv_disp_draw_buf_init(&t, a, b, 1024 * 600);
  static lv_disp_drv_t d; lv_disp_drv_init(&d); d.hor_res = 1024; d.ver_res = 600; d.draw_buf = &t; d.flush_cb = envoie; d.direct_mode = 1; lv_disp_drv_register(&d);
  return true;
}

// ---------- Tactile GT911 ----------
static uint8_t gt = 0; static uint16_t gtX = 1024, gtY = 600;
static bool gtLit(uint16_t r, uint8_t *d, int n) {
  Wire.beginTransmission(gt); Wire.write(r >> 8); Wire.write(r & 255); if (Wire.endTransmission()) return false;
  if (Wire.requestFrom((int)gt, n) != n) return false;
  for (int i = 0; i < n; i++) d[i] = Wire.read();
  return true;
}
static bool touche(int &x, int &y) {                  // vrai si un doigt est pose
  static bool pose = false; static int px, py; static uint32_t vu; uint8_t s, d[4];
  if (gt && gtLit(0x814E, &s, 1) && (s & 0x80)) {
    pose = (s & 15) > 0 && gtLit(0x8150, d, 4);
    if (pose) { px = (d[0] | d[1] << 8) * 1024L / gtX; py = (d[2] | d[3] << 8) * 600L / gtY; vu = millis(); }
    Wire.beginTransmission(gt); Wire.write(0x81); Wire.write(0x4E); Wire.write((uint8_t)0); Wire.endTransmission();
  }
  if (pose && millis() - vu > 300) pose = false;      // jamais de doigt fantome
  x = constrain(px, 0, 1023); y = constrain(py, 0, 599); return pose;
}
static void lireDoigt(lv_indev_drv_t *, lv_indev_data_t *o) { int x, y; bool p = touche(x, y); o->point.x = x; o->point.y = y; o->state = p ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL; doigt = p; if (p) dernierSigne = millis(); }
static void demarreTactile() {
  pinMode(PIN_TP_INT, OUTPUT); digitalWrite(PIN_TP_INT, LOW); exio(TP_RST, false); delay(20); exio(TP_RST, true); delay(10); delay(60); pinMode(PIN_TP_INT, INPUT); delay(60);
  for (uint8_t a : {0x5D, 0x14}) { Wire.beginTransmission(a); if (Wire.endTransmission() == 0) { gt = a; break; } }
  uint8_t d[4]; if (gt && gtLit(0x8048, d, 4)) { int w = d[0] | d[1] << 8, h = d[2] | d[3] << 8; if (w > 100 && w < 5000 && h > 100 && h < 5000) { gtX = w; gtY = h; } }
  Serial.printf("Tactile : %s (0x%02X, %u x %u)\n", gt ? "ok" : "ABSENT", gt, gtX, gtY);
}

// ---------- Capteurs, tous facultatifs ----------
static bool regs(uint8_t a, uint8_t r, uint8_t *d, int n) { Wire.beginTransmission(a); Wire.write(r); if (Wire.endTransmission(false)) return false; if (Wire.requestFrom((int)a, n) != n) return false; for (int i = 0; i < n; i++) d[i] = Wire.read(); return true; }
static void reg8(uint8_t a, uint8_t r, uint8_t v) { Wire.beginTransmission(a); Wire.write(r); Wire.write(v); Wire.endTransmission(); }
static uint8_t bme = 0, cal1[26], cal2[7]; static bool ina = false;
static void chercheCapteurs() {
  uint8_t id;
  for (uint8_t a : {0x76, 0x77}) if (regs(a, 0xD0, &id, 1) && id == 0x60) { bme = a; break; }
  if (bme) { regs(bme, 0x88, cal1, 26); regs(bme, 0xE1, cal2, 7); reg8(bme, 0xF2, 1); reg8(bme, 0xF4, 0x27); reg8(bme, 0xF5, 0xA0); }
  Wire.beginTransmission(0x40); ina = Wire.endTransmission() == 0;
  if (ina) { Wire.beginTransmission(0x40); Wire.write(0); Wire.write(0x3F); Wire.write(0xFF); Wire.endTransmission(); }   // 32 V, +/-320 mV, moyenne de 128
  Serial.printf("Meteo : %s   Batterie : %s\n", bme ? "ok" : "absent", ina ? "ok" : "absent");
}
static void lireMeteo() {
  uint8_t d[8]; if (!bme || !regs(bme, 0xF7, d, 8)) { e.meteo = false; return; }
  auto U = [](uint8_t *c, int i) { return (uint16_t)(c[i] | c[i + 1] << 8); }; auto S = [](uint8_t *c, int i) { return (int16_t)(c[i] | c[i + 1] << 8); };
  double p = (d[0] << 12) | (d[1] << 4) | (d[2] >> 4), t = (d[3] << 12) | (d[4] << 4) | (d[5] >> 4), h = (d[6] << 8) | d[7];
  double a = (t / 16384 - U(cal1, 0) / 1024.0) * S(cal1, 2), b = t / 131072 - U(cal1, 0) / 8192.0, f = a + b * b * S(cal1, 4);
  double v1 = f / 2 - 64000, v2 = v1 * v1 * S(cal1, 16) / 32768 + v1 * S(cal1, 14) * 2; v2 = v2 / 4 + S(cal1, 12) * 65536.0;
  v1 = (S(cal1, 10) * v1 * v1 / 524288 + S(cal1, 8) * v1) / 524288; v1 = (1 + v1 / 32768) * U(cal1, 6);
  double P = 0; if (v1 != 0) { P = 1048576 - p; P = (P - v2 / 4096) * 6250 / v1; P += (S(cal1, 22) * P * P / 2147483648.0 + P * S(cal1, 20) / 32768 + S(cal1, 18)) / 16; }
  int16_t h4 = (int8_t)cal2[3] * 16 | (cal2[4] & 15), h5 = (int8_t)cal2[5] * 16 | (cal2[4] >> 4);
  double x = f - 76800; x = (h - (h4 * 64.0 + h5 / 16384.0 * x)) * (S(cal2, 0) / 65536.0 * (1 + (int8_t)cal2[6] / 67108864.0 * x * (1 + cal2[2] / 67108864.0 * x))); x *= 1 - cal1[25] * x / 524288;
  float T = f / 5120, H = constrain(x, 0, 100); P /= 100;
  bool ok = T > -40 && T < 85 && P > 300 && P < 1100; if (ok != e.meteo || (ok && (fabsf(T - e.T) >= .5f || fabsf(H - e.H) >= 1))) aRedessiner = true;
  e.meteo = ok; if (ok) { e.T = T; e.H = H; e.P = P; }
}
static bool batterieVide = false;
static void lireBatterie() {
  uint8_t s[2], v[2]; if (!ina || !regs(0x40, 1, s, 2) || !regs(0x40, 2, v, 2)) { e.batterie = false; return; }
  static float lisse = 0; float I = (int16_t)(s[0] << 8 | s[1]) * 1e-5f / SHUNT, V = ((v[0] << 8 | v[1]) >> 3) * 0.004f;   // I > 0 : decharge
  float repos = V + I * 0.15f; lisse = lisse == 0 ? repos : lisse * .9f + repos * .1f;                                         // compense la chute interne
  static const float TV[] = {3.30f, 3.60f, 3.70f, 3.75f, 3.80f, 3.87f, 3.95f, 4.05f, 4.15f}; static const int TP[] = {0, 10, 20, 30, 45, 60, 75, 90, 100};
  int p = 0; for (int i = 1; i < 9; i++) if (lisse >= TV[i]) p = TP[i]; else if (lisse > TV[i - 1]) { p = TP[i - 1] + (TP[i] - TP[i - 1]) * (lisse - TV[i - 1]) / (TV[i] - TV[i - 1]); break; }
  bool ch = I < -0.05f, pl = !ch && I < 0.01f && V > 4.1f; if (ch && p > 99) p = 99; if (pl) p = 100;
  if (p != e.bat || ch != e.charge || pl != e.pleine || !e.batterie) aRedessiner = true;
  static int vide = 0; vide = (!ch && V > 2.0f && V < 3.2f) ? vide + 1 : 0; batterieVide = vide >= 5;   // 10 s sous 3,2 V : on s'arrete
  e.bat = p; e.charge = ch; e.pleine = pl; e.batterie = true;
}

// ---------- Radar, par RS485 ----------
// $V,numero,instant_ms,vitesse_cm_s,ecart_pour_mille,mesures*SS   $D,numero*SS (douteuse)   $H,...*SS (signe de vie)
static void lireRadar() {
  static char l[96]; static int n = 0; static long dernier = -1;
  while (Serial1.available()) {
    char c = Serial1.read(); if (c == '$') n = 0; if (n < 95) l[n++] = c; if (c != '\n') continue;
    l[n] = 0; n = 0; char *et = strchr(l, '*'); if (l[0] != '$' || !et) continue;
    uint8_t s = 0; for (char *p = l + 1; p < et; p++) s ^= *p;
    if (s != strtoul(et + 1, NULL, 16)) continue;                       // ligne abimee : on l'ignore
    *et = 0; dernierRadar = millis(); if (!e.radar) { e.radar = true; aRedessiner = true; }
    long k, t, v, q, m;
    if (sscanf(l, "$V,%ld,%ld,%ld,%ld,%ld", &k, &t, &v, &q, &m) == 5 && k != dernier) {
      dernier = k; dernierSigne = millis();
      if (v > 3000 && v < 13000) { ajouteTir(e, v / 100.0f, t); e.dernier = lv_tick_get(); } else e.douteuse = true;
      aRedessiner = true;
    } else if (sscanf(l, "$D,%ld", &k) == 1 && k != dernier) { dernier = k; e.douteuse = true; dernierSigne = millis(); aRedessiner = true; }
  }
  if (e.radar && millis() - dernierRadar > 3000) { e.radar = false; aRedessiner = true; }
}

// ---------- Marche, arret, memoire ----------
// ---------- Carte SD ----------
// Selection par EXIO4 de la carte d'extension. La bibliotheque veut une broche : GPIO6, libre, ne sert a rien d'autre.
static bool avecCarte(bool (*f)(fs::FS &)) {
  disableLoopWDT(); SPI.begin(12, 13, 11, -1); exio(SD_CS, true);
  SPI.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0)); for (int i = 0; i < 20; i++) SPI.transfer(0xFF); SPI.endTransaction();
  exio(SD_CS, false); bool vue = SD.begin(6, SPI, 10000000, "/sd", 3) && SD.cardType() != CARD_NONE; bool ok = vue && f(SD);
  SD.end(); exio(SD_CS, true); SPI.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0)); SPI.transfer(0xFF); SPI.transfer(0xFF); SPI.endTransaction(); SPI.end();
  pinMode(6, INPUT); if (dalle && !resteEteint) enableLoopWDT();
  e.carte = !vue ? (e.carte ? 2 : 0) : ok ? 1 : 2; return ok;
}
static uint32_t empreinte() { uint32_t h = 2166136261u; for (size_t i = 0; i < sizeof(e.c); i++) h = (h ^ ((uint8_t *)&e.c)[i]) * 16777619u; return h; }
static uint32_t surCarte = 0;                     // ce que la carte contient deja
static void copieCarte() { if (e.carte != 1 || empreinte() == surCarte) return; if (avecCarte([](fs::FS &f) { return carteEcrit(f, e); })) surCarte = empreinte(); aRedessiner = true; }
static bool vierge() { return !e.c.nb && !e.nb && e.p.nb == 1 && e.p.l[0].marque == AUTRE && !e.p.l[0].perso; }
static void chercheCarte() {                      // au demarrage, ou bouton Lire la carte
  static bool reprise; reprise = false; e.carte = 0;
  bool ok = avecCarte([](fs::FS &f) { if (vierge()) reprise = carteLit(f, e); return carteEcrit(f, e); });
  if (ok) surCarte = empreinte(); Serial.printf("Carte SD : %s%s\n", ok ? "ok" : e.carte ? "ERREUR" : "absente", reprise ? ", sauvegarde reprise" : "");
  if (reprise) aSauver = millis() | 1; aRedessiner = true;
}
static void sauve() {
  copieCarte();
  if (e.maintenant) e.r.vueLe = e.maintenant;
  bool ok = memo.putBytes("r", &e.r, sizeof(e.r)) == sizeof(e.r) && memo.putBytes("lanceurs", &e.p, sizeof(e.p)) == sizeof(e.p);
  static uint32_t vu = 0; uint32_t h = empreinte();                    // le carnet n'est reecrit que s'il a change
  if (h != vu) { if (memo.putBytes("series", &e.c, sizeof(e.c)) == sizeof(e.c)) vu = h; else ok = false; }
  if (!ok) Serial.println("Memoire : ECHEC");
  if (ok == e.memoireKo) { e.memoireKo = !ok; aRedessiner = true; }
  aSauver = 0; if (dalle) esp_lcd_rgb_panel_restart(dalle);
}
static void lireDate() { time_t t = time(NULL); e.maintenant = t > 1767225600 ? (uint32_t)t : 0; }
static int bcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }
static uint8_t dcb(int v) { return v / 10 << 4 | v % 10; }
static void lireHorloge() {                       // horloge PCF85063 : garde l'heure tant qu'elle est alimentee
  uint8_t d[7]; if (!regs(0x51, 0x04, d, 7)) { Serial.println("Horloge : absente"); return; }
  int an = 2000 + bcd(d[6]), mo = bcd(d[5] & 31), jo = bcd(d[3] & 63), h = bcd(d[2] & 63), mi = bcd(d[1] & 127), se = bcd(d[0] & 127);
  bool ok = !(d[0] & 0x80) && an >= 2026 && mo >= 1 && mo <= 12 && jo >= 1 && jo <= 31 && h < 24 && mi < 60 && se < 60; Serial.printf("Horloge : %s\n", ok ? "ok" : "a regler");
  if (ok) { struct timeval v = {(time_t)(enDate({jo, mo, an, h}) + mi * 60 + se), 0}; settimeofday(&v, NULL); }
}
static void regleDate(uint32_t t) {
  struct timeval v = {(time_t)t, 0}; settimeofday(&v, NULL); lireDate(); Jour j = enJour(t);
  reg8(0x51, 0x00, 0x21);                         // arret, quartz 12,5 pF
  Wire.beginTransmission(0x51); Wire.write(0x04); for (uint8_t x : {dcb(t % 60), dcb(t / 60 % 60), dcb(j.h), dcb(j.j), (uint8_t)((t / 86400 + 4) % 7), dcb(j.m), dcb(j.a % 100)}) Wire.write(x); Wire.endTransmission();
  reg8(0x51, 0x00, 0x01);                         // marche
}
static void surChange() { aSauver = millis() | 1; dernierSigne = millis(); }
static bool boutonConnu = false;      // des qu'un bouton a servi une fois, toucher l'ecran ne rallume plus (sac, transport)
static bool appui() {                 // il faut avoir vu le bouton relache avant d'accepter un appui
  static bool relache = false;
  if (digitalRead(PIN_BOUTON)) { relache = true; return false; }
  if (!relache) return false;
  delay(40); if (digitalRead(PIN_BOUTON)) return false;
  if (!boutonConnu) { boutonConnu = true; memo.putBool("bouton", true); }
  return true;
}
struct Aide { void (*f)(void *, int); void *a; TaskHandle_t t; SemaphoreHandle_t va, fini; };
static Aide aide;
static void deuxieme(void *) { for (;;) { xSemaphoreTake(aide.va, portMAX_DELAY); if (!aide.f) break; aide.f(aide.a, 1); xSemaphoreGive(aide.fini); } xSemaphoreGive(aide.fini); vTaskDelete(NULL); }
static void aDeux(void (*f)(void *, int), void *a) {
  aide.f = f; aide.a = a; if (!aide.t) { f(a, 0); f(a, 1); return; }
  xSemaphoreGive(aide.va); f(a, 0); xSemaphoreTake(aide.fini, portMAX_DELAY);
}
static void animation() {
  uint16_t *fond = (uint16_t *)ps_malloc(ACCUEIL_TRAVAIL); if (!fond) return;
  aide.va = xSemaphoreCreateBinary(); aide.fini = xSemaphoreCreateBinary();
  if (xTaskCreatePinnedToCore(deuxieme, "anim", 8192, NULL, 1, &aide.t, 0) != pdPASS) aide.t = NULL;
  static int nb, lentes; static uint32_t debut, avant; nb = lentes = 0; debut = avant = millis();
  static bool leve = false;                           // toucher l'ecran passe l'animation
  accueil({ [] { return (uint32_t)millis(); }, [] { return tampons[cache]; }, [] { montre(tampons[cache]); cache ^= 1; uint32_t t = millis(); if (nb++ && t - avant > 60) lentes++; avant = t; },
            aDeux,
            [] { int x, y; bool p = touche(x, y); if (!p) leve = true; return p && leve; } }, fond);
  Serial.printf("Animation : %d images en %u ms, %d en retard\n", nb, (unsigned)(avant - debut), lentes);     // la dalle affiche 24 images par seconde
  lv_disp_get_default()->driver->draw_buf->buf_act = tampons[cache];      // l'interface commence dans l'image cachee, jamais dans celle qu'on voit
  if (aide.t) { aide.f = NULL; xSemaphoreGive(aide.va); xSemaphoreTake(aide.fini, portMAX_DELAY); aide.t = NULL; }
  vSemaphoreDelete(aide.va); vSemaphoreDelete(aide.fini); free(fond);
}
static bool demandeArret = false;
static void eteindre() { demandeArret = true; }

static void veille() {
  lireDate(); if (e.nb) { nouvelleSerie(e); aSauver = 1; }   // la serie en cours n'est pas perdue
  if (aSauver) sauve();
  exio(RETRO, false); relais(false); resteEteint = true;
  if (dalle) { esp_lcd_panel_del(dalle); dalle = NULL; }
  disableLoopWDT(); for (int i = 0; i < 250 && !digitalRead(PIN_BOUTON); i++) delay(20);
  int x, y; for (int i = 0; i < 20; i++) { touche(x, y); delay(20); }
  bool chargeAvant = e.charge;
  for (uint32_t k = 0;; k++) {
    esp_sleep_enable_timer_wakeup(120000); esp_light_sleep_start();
    if (appui() || (!boutonConnu && touche(x, y))) { resteEteint = false; ESP.restart(); }
    if (ina && k % 40 == 0) { lireBatterie(); if (e.charge && !chargeAvant) ESP.restart(); chargeAvant = e.charge; }   // on vient de brancher : montre la charge
  }
}

void setup() {
  Serial.begin(115200); pinMode(PIN_BOUTON, INPUT_PULLUP); digitalWrite(PIN_CANTX, HIGH); pinMode(PIN_CANTX, OUTPUT); digitalWrite(PIN_CANTX, HIGH);   // l'emetteur CAN reste muet
 
  Wire.begin(8, 9, 400000); Wire.setTimeOut(50);
  bool ext = false; for (int i = 0; i < 20 && !ext; i++) { ext = ecrit(0x24, 0x01); if (!ext) delay(50); }
#ifndef EMULATEUR
  if (!ext) for (;;) { Serial.println("Ce programme est pour l'ecran, pas pour la petite carte du radar. Reinstalle le bon programme."); delay(3000); }   // ne touche a aucune autre broche
#endif
   exio(0, false); relais(false);
  exio(LCD_RST, false); delay(20); exio(LCD_RST, true); delay(50);
  Serial.printf("\nChrony ecran 0.9.3   extension %s   PSRAM %u Ko\n", ext ? "ok" : "ABSENTE", (unsigned)(ESP.getPsramSize() / 1024));
  memo.begin("chrony"); boutonConnu = memo.getBool("bouton", false); Reglages lu; if (memo.getBytesLength("r") == sizeof(lu)) { memo.getBytes("r", &lu, sizeof(lu)); if (lu.version == e.r.version) e.r = lu; }
  static Parc pl; if (memo.getBytesLength("lanceurs") == sizeof(pl)) { memo.getBytes("lanceurs", &pl, sizeof(pl)); if (valide(pl)) e.p = pl; }
  static Carnet cl; if (memo.getBytesLength("series") == sizeof(cl)) { memo.getBytes("series", &cl, sizeof(cl)); if (valide(cl)) e.c = cl; }
  lireHorloge(); lireDate(); chercheCarte();
  lv_init();
  if (!demarreDalle()) { Serial.println("Ecran : ECHEC, verifie que la PSRAM est sur OPI"); delay(5000); ESP.restart(); }
  demarreTactile(); chercheCapteurs();
  static lv_indev_drv_t i; lv_indev_drv_init(&i); i.type = LV_INDEV_TYPE_POINTER; i.read_cb = lireDoigt; lv_indev_drv_register(&i);
  Serial1.setRxBufferSize(1024); Serial1.begin(115200, SERIAL_8N1, RS_RX, RS_TX);
  lireMeteo(); lireBatterie();
  if (esp_reset_reason() != ESP_RST_SW) resteEteint = false;
  e.eteint = resteEteint; if (e.eteint && !e.charge && !e.pleine) veille();
  if (!e.eteint) { exio(RETRO, true); animation(); }
  interfaceDebut(&e, surChange, eteindre, regleDate, chercheCarte); lv_refr_now(NULL);
  relais(!e.eteint); exio(RETRO, true); dernierSigne = millis(); enableLoopWDT();
}

void loop() {
  static uint32_t tic = millis(), lent = 0; uint32_t t = millis();
  lv_tick_inc(t - tic); tic = t;
  lireRadar();
  if (t - lent > 2000) { lent = t; lireDate(); lireMeteo(); lireBatterie(); }
  if (aRedessiner) { aRedessiner = false; interfaceDessine(); }
  lv_timer_handler();
  t = millis();                         // apres les evenements, sinon les ecarts deviennent negatifs
  if (aSauver && (int32_t)(t - aSauver) > 3000) sauve();
  if (e.eteint) { if ((doigt && !boutonConnu) || appui()) { resteEteint = false; ESP.restart(); } if ((int32_t)(t - dernierSigne) > 10000) veille(); }
  else if (demandeArret || batterieVide || appui() || ((int32_t)(t - dernierSigne) > (int32_t)ARRET_AUTO)) veille();
  delay(3);
}
