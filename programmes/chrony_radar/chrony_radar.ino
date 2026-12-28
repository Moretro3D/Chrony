/*  Chrony paintball, programme du radar (CDM324), version 0.4
    Mesure la vitesse et l'envoie a l'ecran par RS485. Le moniteur serie garde toutes les commandes de test.
    MAX3485 : DI = GPIO17, RO = GPIO18, DE et RE ensemble = GPIO16
    Carte : ESP32-S3, coeur Arduino "esp32" 3.x, moniteur serie 115200 bauds

    GPIO4 = sortie de l'ampli (0 a 3,3 V)      GPIO5 = signal de test 14,7 kHz

    Commandes (moniteur serie) :
      b  mode bille (130 a 400 fps)       m  mode main (1 a 10 m/s)
      n  niveau : bruit et saturation     t  signal de test GPIO5 marche/arret
      c  mesure la cadence reelle du convertisseur
      e  enregistre le signal brut de chaque tir, marche/arret (arret au demarrage)
      l  ecoute 10 s, puis affiche le moment le plus fort (pour un tir manque)  */
#include <math.h>
#include <stdint.h>
#include <string.h>
#ifdef ARDUINO
#include <Wire.h>
#include "esp_adc/adc_continuous.h"
#include "esp_timer.h"
#endif

// ---------- Reglages ----------
const float FS_DEMANDE = 80000.0f;  // echantillons par seconde demandes
static float FS       = FS_DEMANDE; // cadence reelle, mesuree au demarrage
const float F_RADAR   = 24.125e9f;  // frequence du radar (Hz)
const float CORR      = 1.000f;     // correction face a un chrony de reference
const float SEUIL_DB  = 14.0f;      // pic minimum au-dessus du bruit
const float HAUTEUR  = 0.050f;      // du centre du radar a l'axe du canon (m), a mesurer
const float FREIN    = 0.023f;     // ralentissement dans l'air, calibre .68 (par metre)
const float DOUTE    = 1.5f;       // au-dela (%), la mesure est annoncee douteuse
const float V_MIN = 40, V_MAX = 122;     // bille, m/s
const int   N_BILLE = 512, PAS_BILLE = 128;   // 6,4 ms, une mesure toutes les 1,6 ms
const int   N_MINI = 5;                       // mesures minimum pour afficher une vitesse
const int   N_MAIN  = 4096;                   // 51 ms

const float HZ_PAR_MS = 2.0f * F_RADAR / 299792458.0f;  // 160,9 Hz par m/s
const float FPS = 3.28084f;

// ---------- Suivi d'une bille ----------
struct Mesure { float v, db; };   // vitesse (m/s) et pic au-dessus du bruit (dB)

// Regroupe les mesures successives d'une meme bille
struct Suivi {
  static const int MAX = 80;
  Mesure m[MAX]; int n = 0, vide = 0; bool continu = false;
  // 0 = rien, 1 = bille terminee, 2 = signal continu (pas une bille)
  int ajoute(Mesure x) {
    bool ok = x.db >= SEUIL_DB;
    if (ok && n && fabsf(x.v - m[n - 1].v) > 0.05f * m[n - 1].v) {
      if (n <= 3) n = 0; else ok = false;     // debut flou : on repart d'ici
    }
    if (ok) {
      vide = 0;
      if (n < MAX) { m[n++] = x; return 0; }
      if (!continu) { continu = true; return 2; }
      return 0;
    }
    if (++vide < 5) return 0;
    int r = (!continu && n >= 3) ? 1 : 0;
    if (!r) efface();
    return r;
  }
  void efface() { n = 0; vide = 0; continu = false; }
  // Vitesse en sortie de canon. De pres, le radar voit la bille de biais et lit trop bas ;
  // plus loin, elle a ralenti. On ajuste donc les deux effets sur toute la suite de mesures.
  // erreur = ecart moyen (%) entre les mesures et la courbe attendue
  Mesure resultat(float *erreur = NULL) const {
    int d = n > 6 ? 2 : n > 4 ? 1 : 0;           // les premieres mesures sont souvent floues
    float best = 1e9f, v0b = m[n - 1].v, pic = 0;
    for (int i = 0; i < n; i++) if (m[i].db > pic) pic = m[i].db;
    for (float x0 = 0.05f; x0 <= 1.2f; x0 += 0.01f) {   // distance a la premiere mesure
      float v0 = m[n - 1].v, e = 0;
      for (int tour = 0; tour < 4; tour++) {
        float sw = 0, sv = 0, se = 0;
        for (int i = d; i < n; i++) {
          float t = i * PAS_BILLE / FS, vx = v0 * expf(-FREIN * x0);
          float x = x0 + logf(1 + FREIN * vx * t) / FREIN;
          float g = expf(-FREIN * x) * x / sqrtf(x * x + HAUTEUR * HAUTEUR);
          float w = powf(10, m[i].db / 20); if (w > 30) w = 30;
          float r = m[i].v / g;
          sw += w; sv += w * r; se += w * r * r;
        }
        v0 = sv / sw; e = se / sw - v0 * v0;
      }
      if (e < best) { best = e; v0b = v0; }
    }
    if (erreur) *erreur = 100 * sqrtf(best > 0 ? best : 0) / v0b;
    return { v0b, pic };
  }
};

// ---------- Calcul ----------
static float fen_[N_MAIN]; static int fenN_ = 0;   // fenetre de Hann, calculee une seule fois
static float re_[N_MAIN], im_[N_MAIN], mag_[N_MAIN / 2], tri_[N_MAIN / 2];

static void fft(float *re, float *im, int n) {
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int len = 2; len <= n; len <<= 1) {
    float a = -2.0f * (float)M_PI / len, wr = cosf(a), wi = sinf(a);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int p = i + k, q = p + len / 2;
        float xr = re[q] * cr - im[q] * ci, xi = re[q] * ci + im[q] * cr;
        re[q] = re[p] - xr; im[q] = im[p] - xi; re[p] += xr; im[p] += xi;
        float t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
      }
    }
  }
}

// k-ieme plus petite valeur (modifie le tableau)
static float kieme(float *a, int n, int k) {
  int g = 0, d = n - 1;
  while (g < d) {
    float p = a[k]; int i = g, j = d;
    do {
      while (a[i] < p) i++;
      while (p < a[j]) j--;
      if (i <= j) { float t = a[i]; a[i] = a[j]; a[j] = t; i++; j--; }
    } while (i <= j);
    if (j < k) g = i;
    if (k < i) d = j;
  }
  return a[k];
}


static Mesure analyse(const uint16_t *x, int n, float vmin, float vmax) {
  float moy = 0;
  for (int i = 0; i < n; i++) moy += x[i];
  moy /= n;
  if (fenN_ != n) { for (int i = 0; i < n; i++) fen_[i] = 0.5f - 0.5f * cosf(2 * (float)M_PI * i / (n - 1)); fenN_ = n; }
  for (int i = 0; i < n; i++) {
    re_[i] = (x[i] - moy) * fen_[i];
    im_[i] = 0;
  }
  fft(re_, im_, n);
  int a = (int)(vmin * HZ_PAR_MS * n / FS), b = (int)(vmax * HZ_PAR_MS * n / FS) + 1;
  if (a < 2) a = 2;
  if (b > n / 2 - 2) b = n / 2 - 2;
  int pic = a;
  for (int i = a - 1; i <= b + 1; i++) {
    mag_[i] = re_[i] * re_[i] + im_[i] * im_[i] + 1e-3f;
    if (i >= a && i <= b && mag_[i] > mag_[pic]) pic = i;
  }
  int m = b - a + 1;
  memcpy(tri_, mag_ + a, m * sizeof(float));
  float bruit = kieme(tri_, m, m / 2);
  float l = logf(mag_[pic - 1]), c = logf(mag_[pic]), r = logf(mag_[pic + 1]);
  float den = l - 2 * c + r, dec = fabsf(den) > 1e-6f ? 0.5f * (l - r) / den : 0;
  if (dec > 0.5f) dec = 0.5f;
  if (dec < -0.5f) dec = -0.5f;
  return { (pic + dec) * FS / n / HZ_PAR_MS * CORR, 10 * log10f(mag_[pic] / bruit) };
}

// ---------- Signal brut ----------
const int N_BRUT = 8192, L_BRUT = 64;       // 102 ms gardees, 64 mesures par ligne

// Une ligne "#B debut mesures controle" : 3 chiffres hexadecimaux par mesure, controle = XOR des caracteres
static void ligneBrut(char *s, int debut, const uint16_t *x, int m) {
  static const char H[] = "0123456789ABCDEF";
  int p = sprintf(s, "#B %05d ", debut); uint8_t c = 0;
  for (int i = 0; i < m; i++) for (int d = 8; d >= 0; d -= 4) { char h = H[(x[i] >> d) & 15]; s[p++] = h; c ^= h; }
  sprintf(s + p, " %02X", c);
}

// Cherche dans un long enregistrement le moment qui ressort le plus du bruit habituel de chaque frequence.
// Un parasite permanent est donc ignore. Renvoie le milieu de ce moment, force = ecart en dB
static int cherche(const uint16_t *x, int n, float *force, void (*entretemps)() = NULL) {
  static float moy[N_BILLE / 2]; int nb = 0, ou = 0; float best = -1e9f;
  memset(moy, 0, sizeof(moy));
  int a = (int)(V_MIN * HZ_PAR_MS * N_BILLE / FS), b = (int)(V_MAX * HZ_PAR_MS * N_BILLE / FS) + 1;
  if (b > N_BILLE / 2 - 2) b = N_BILLE / 2 - 2;
  for (int i = 0; i + N_BILLE <= n; i += N_BILLE / 2, nb++) {
    analyse(x + i, N_BILLE, V_MIN, V_MAX); if (entretemps) entretemps();
    for (int k = a; k <= b; k++) moy[k] += log10f(mag_[k]);
  }
  for (int i = 0; i + N_BILLE <= n; i += N_BILLE / 2) {
    analyse(x + i, N_BILLE, V_MIN, V_MAX); if (entretemps) entretemps();
    for (int k = a; k <= b; k++) { float e = log10f(mag_[k]) - moy[k] / nb; if (e > best) { best = e; ou = i + N_BILLE / 2; } }
  }
  *force = 10 * best; return ou;
}

// ---------- Materiel ----------
#ifdef ARDUINO
const int PIN_DI = 17, PIN_RO = 18, PIN_DE = 16;
const int PIN_TEST = 5;                       // GPIO4 = ADC1 canal 3
static adc_continuous_handle_t adc;
static uint16_t tampon[N_MAIN];
static uint8_t brut[1024];
static int rempli = 0;
static char mode = 'b';
static bool testOn = false, cadenceOk = true;
static uint32_t numero = 0, perdus = 0;
static volatile bool deborde = false;
static Suivi suivi;
static bool enregistre = false, coupe = false;
static uint16_t anneau[N_BRUT]; static uint32_t nAnneau = 0;      // les 102 dernieres ms
static uint16_t *longue = NULL; static int nLongue = 0, maxLongue = 0;   // ecoute de 10 s

// ---------- Liaison avec l'ecran ----------
// $V,numero,instant_ms,vitesse_cm_s,ecart_pour_mille,mesures*SS   $D,numero*SS   $H,debordements,cadence*SS
// Un tir est envoye deux fois : l'ecran jette le doublon grace au numero
static char aRepeter[64] = ""; static uint32_t quandRepeter = 0;
static void envoie(const char *corps) {
  uint8_t s = 0; for (const char *p = corps; *p; p++) s ^= *p;
  Serial1.printf("$%s*%02X\n", corps, s);
}
static void envoieTir(const char *corps) {
  if (*aRepeter) envoie(aRepeter);                       // un autre tir arrive : on repete le precedent tout de suite
  envoie(corps); strcpy(aRepeter, corps); quandRepeter = millis() + 40;
}
static void battement() {
  static uint32_t t = 0;
  if (*aRepeter && (int32_t)(millis() - quandRepeter) >= 0) { envoie(aRepeter); *aRepeter = 0; }
  if (millis() - t >= 1000 && mode == 'b') { t = millis(); char c[48]; snprintf(c, 48, "H,%lu,%.0f", (unsigned long)perdus, FS); envoie(c); }
}

static bool IRAM_ATTR surDebordement(adc_continuous_handle_t, const adc_continuous_evt_data_t *, void *) {
  deborde = true; return false;
}

static void demarreADC() {
  adc_continuous_handle_cfg_t h = {};
  h.max_store_buf_size = 32768; h.conv_frame_size = 1024;
  ESP_ERROR_CHECK(adc_continuous_new_handle(&h, &adc));
  static adc_digi_pattern_config_t p = {};
  p.atten = ADC_ATTEN_DB_12; p.channel = ADC_CHANNEL_3; p.unit = ADC_UNIT_1; p.bit_width = 12;
  adc_continuous_config_t c = {};
  c.pattern_num = 1; c.adc_pattern = &p; c.sample_freq_hz = (uint32_t)FS_DEMANDE;
  c.conv_mode = ADC_CONV_SINGLE_UNIT_1; c.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;
  ESP_ERROR_CHECK(adc_continuous_config(adc, &c));
  adc_continuous_evt_cbs_t e = {}; e.on_pool_ovf = surDebordement;
  ESP_ERROR_CHECK(adc_continuous_register_event_callbacks(adc, &e, NULL));
  ESP_ERROR_CHECK(adc_continuous_start(adc));
}

// La vitesse depend directement de la cadence : on la mesure avec l'horloge a quartz
static void mesureCadence() {
  uint32_t lus = 0, total = 0;
  int64_t t0 = esp_timer_get_time();
  while (esp_timer_get_time() - t0 < 200000) adc_continuous_read(adc, brut, sizeof(brut), &lus, 20);
  uint32_t doublons = 0; uint16_t avant = 65535;
  deborde = false; t0 = esp_timer_get_time();
  while (esp_timer_get_time() - t0 < 2000000) {
    if (adc_continuous_read(adc, brut, sizeof(brut), &lus, 20) != ESP_OK) continue;
    for (uint32_t i = 0; i + SOC_ADC_DIGI_RESULT_BYTES <= lus; i += SOC_ADC_DIGI_RESULT_BYTES) {
      uint16_t v = ((adc_digi_output_data_t *)&brut[i])->type2.data;
      if ((total & 1) && v == avant) doublons++;
      avant = v; total++;
    }
  }
  float f = total * 1e6f / (float)(esp_timer_get_time() - t0);
  Serial.printf("Cadence reelle : %.0f mesures/s (demandee %.0f)\n", f, FS_DEMANDE);
  bool horsPlage = deborde || f < 0.5f * FS_DEMANDE || f > 1.2f * FS_DEMANDE, doubles = total && doublons > 0.45f * total;
  cadenceOk = !horsPlage && !doubles;           // sinon chaque tir est annonce douteux, aussi a l'ecran
  if (horsPlage) Serial.println("ATTENTION : cadence douteuse, tirs annonces douteux"); else FS = f;
  if (doubles) Serial.println("ATTENTION : mesures en double, envoie-moi ce message");
  deborde = false; rempli = 0; suivi.efface();
}

// Pendant l'affichage le radar n'ecoute pas : on arrete le convertisseur, puis on repart a neuf
static void reprend() {
  ESP_ERROR_CHECK(adc_continuous_flush_pool(adc));      // jette les anciennes mesures
  deborde = false; rempli = 0; nAnneau = 0; suivi.efface();
  ESP_ERROR_CHECK(adc_continuous_start(adc));
}
// x : tampon tournant de "taille" mesures, lu a partir de "debut"
static void afficheBrut(const char *nom, const uint16_t *x, uint32_t debut, int n, int taille) {
  static char s[16 + 3 * L_BRUT + 8]; uint16_t v[L_BRUT];
  Serial.printf("#BRUT %s %.1f %d %.3f\n", nom, FS, n, HAUTEUR);
  for (int i = 0; i < n; i += L_BRUT) {
    int m = n - i < L_BRUT ? n - i : L_BRUT;
    for (int k = 0; k < m; k++) v[k] = x[(debut + i + k) % taille];
    ligneBrut(s, i, v, m); Serial.println(s);
    battement();                                        // l'ecran sait que le radar est toujours la
  }
  Serial.println("#FIN");
}
static void afficheTir() {
  adc_continuous_stop(adc);
  char nom[16]; snprintf(nom, 16, "%lu", (unsigned long)numero);
  int n = nAnneau < N_BRUT ? nAnneau : N_BRUT;
  afficheBrut(nom, anneau, nAnneau - n, n, N_BRUT);
  Serial.println("Enregistre. Tu peux tirer la bille suivante.");
  reprend(); coupe = true;                    // le bloc en cours est perime
}
static void ecouteLongue() {
  mode = 'b'; rempli = 0; suivi.efface();
  maxLongue = 800000; longue = (uint16_t *)ps_malloc(maxLongue * 2);
  if (!longue) { maxLongue = 65536; longue = (uint16_t *)malloc(maxLongue * 2); }
  if (!longue) { Serial.println("Pas assez de memoire pour cette ecoute"); return; }
  nLongue = 0; Serial.printf("J'ecoute pendant %.1f s : tire UNE bille maintenant\n", maxLongue / FS);
}
static void finEcoute() {
  adc_continuous_stop(adc);
  Serial.println("Fin de l'ecoute, je cherche. Ne tire pas.");
  float force; int ou = cherche(longue, nLongue, &force, battement), d = ou - N_BRUT / 2;
  if (d > nLongue - N_BRUT) d = nLongue - N_BRUT;
  if (d < 0) d = 0;
  Serial.printf("Moment le plus fort : a %.2f s, %.0f dB au-dessus du bruit habituel\n", ou / FS, force);
  afficheBrut("ecoute", longue, d, nLongue < N_BRUT ? nLongue : N_BRUT, nLongue);
  free(longue); longue = NULL;
  Serial.println("Enregistre.");
  reprend();
}

static void aide() {
  Serial.println("\nb = bille   m = main   n = niveau   t = signal de test (GPIO5)   c = cadence");
  Serial.printf("e = enregistrer chaque tir (%s)   l = ecouter 10 s, pour un tir manque\n", enregistre ? "MARCHE" : "arret");
  Serial.printf("Mode actuel : %c\n", mode);
}

static void niveau(const uint16_t *x, int n) {
  uint16_t lo = 4095, hi = 0; double s = 0, s2 = 0;
  for (int i = 0; i < n; i++) { if (x[i] < lo) lo = x[i]; if (x[i] > hi) hi = x[i]; s += x[i]; }
  s /= n;
  for (int i = 0; i < n; i++) s2 += (x[i] - s) * (x[i] - s);
  const char *avis = (lo < 40 || hi > 4050) ? "SATURE" : (s < 1300 || s > 2700) ? "repos anormal, verifie VREF" : "ok";
  Serial.printf("repos %4.0f  mini %4u  maxi %4u  bruit %5.1f  %s  (debordements %lu)\n",
                s, lo, hi, sqrt(s2 / n), avis, (unsigned long)perdus);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(8, 9, 100000); Wire.beginTransmission(0x24); bool ecran = Wire.endTransmission() == 0; Wire.end();   // circuit present seulement sur l'ecran
  while (ecran) { Serial.println("Ce programme est pour la petite carte du radar, pas pour l'ecran. Reinstalle le bon programme."); delay(3000); }
  pinMode(PIN_DE, OUTPUT); digitalWrite(PIN_DE, HIGH);   // le radar parle, l'ecran ecoute
  Serial1.setTxBufferSize(512); Serial1.begin(115200, SERIAL_8N1, PIN_RO, PIN_DI);
  numero = esp_random() % 100000;            // un redemarrage ne reprend pas un ancien numero
  delay(1500);
  ledcAttach(PIN_TEST, 14716, 8);             // 14 716 Hz = 300 fps
  ledcWrite(PIN_TEST, 0);
  demarreADC();
  mesureCadence();
  Serial.println("Radar du chrony pret");
  aide();
}

static void traite() {
  if (mode == 'b') {
    Mesure x = analyse(tampon, N_BILLE, V_MIN, V_MAX);
    int r = suivi.ajoute(x);
    if (r == 1) {
      float err; Mesure b = suivi.resultat(&err);
      bool doute = !cadenceOk || suivi.n < N_MINI || err > DOUTE; char c[64]; numero++;
      if (doute) snprintf(c, 64, "D,%lu", (unsigned long)numero);
      else snprintf(c, 64, "V,%lu,%lu,%.0f,%.0f,%d", (unsigned long)numero, (unsigned long)millis(), b.v * 100, err * 10, suivi.n);
      envoieTir(c);
      if (doute) Serial.printf("\nMESURE DOUTEUSE (ecart %.1f %%), ne pas en tenir compte :", err);
      Serial.printf("\nBille %lu : %.1f fps  (%.1f m/s)  signal %.0f dB, %d mesures\n",
                    (unsigned long)numero, b.v * FPS, b.v, b.db, suivi.n);
      for (int i = 0; i < suivi.n; i++)
        Serial.printf("   %5.1f ms  %6.1f fps  %4.1f dB\n", i * PAS_BILLE * 1000.0f / FS, suivi.m[i].v * FPS, suivi.m[i].db);
      suivi.efface();
      if (enregistre) { afficheTir(); return; }
    } else if (r == 2) {
      Serial.printf("Signal continu a %.0f Hz (%.1f fps) : pas une bille\n", x.v / CORR * HZ_PAR_MS, x.v * FPS);
    }
    memmove(tampon, tampon + PAS_BILLE, (N_BILLE - PAS_BILLE) * sizeof(uint16_t));
    rempli = N_BILLE - PAS_BILLE;
  } else {
    if (mode == 'm') {
      Mesure x = analyse(tampon, N_MAIN, 1, 10);
      if (x.db >= 20) Serial.printf("Main : %.1f m/s  (%.0f km/h)  signal %.0f dB\n", x.v, x.v * 3.6f, x.db);
    } else {
      static int k = 0;
      if (++k % 10 == 0) niveau(tampon, N_MAIN);
    }
    rempli = 0;
  }
}

void loop() {
  battement();
  while (Serial.available()) {
    char c = Serial.read();
    if (longue) continue;                       // ecoute en cours : on attend la fin
    if (c == 'b' || c == 'm' || c == 'n') { mode = c; rempli = 0; suivi.efface(); aide(); }
    if (c == 'c') mesureCadence();
    if (c == 'e') { enregistre = !enregistre; Serial.printf("Enregistrement de chaque tir : %s\n", enregistre ? "MARCHE" : "arret"); }
    if (c == 'l') ecouteLongue();
    if (c == 't') { testOn = !testOn; ledcWrite(PIN_TEST, testOn ? 128 : 0); Serial.printf("Signal de test : %s\n", testOn ? "MARCHE" : "arret"); }
  }
  if (deborde) { deborde = false; perdus++; rempli = 0; nAnneau = 0; suivi.efface();
    if (longue) { nLongue = 0; Serial.println("Mesures perdues, l'ecoute repart de zero"); } }
  uint32_t lus = 0;
  if (adc_continuous_read(adc, brut, sizeof(brut), &lus, 20) != ESP_OK) return;
  for (uint32_t i = 0; i + SOC_ADC_DIGI_RESULT_BYTES <= lus; i += SOC_ADC_DIGI_RESULT_BYTES) {
    auto *d = (adc_digi_output_data_t *)&brut[i];
    uint16_t v = d->type2.data;
    if (longue) { longue[nLongue++] = v; if (nLongue >= maxLongue) { finEcoute(); return; } continue; }
    if (enregistre) { anneau[nAnneau % N_BRUT] = v; nAnneau++; }
    tampon[rempli++] = v;
    if (rempli >= (mode == 'b' ? N_BILLE : N_MAIN)) { traite(); if (coupe) { coupe = false; return; } }
  }
}
#endif
