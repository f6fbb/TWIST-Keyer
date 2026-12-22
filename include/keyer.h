/***************************************************************************

TWIST-Keyer - balise OOK minimale sur ESP-01 (ESP8266) ou ESP32-C3
CW, OPERA et TWIST, manipulation d'une sortie GPIO.

(C) Jean-Paul ROUBELAT F6FBB

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

***************************************************************************/

#ifndef KEYER_H
#define KEYER_H

#include <Arduino.h>

#define KEYER_VERSION "0.2.4"

#if defined(ESP8266)

// ---------------------------------------------------------------------------
// Broches de l'ESP-01
//   GPIO3 (RX)  : sortie OOK (ou PTT, option). Entree au demarrage, donc pas de parasite :
//                 mettre une resistance de rappel a la masse (actif haut)
//                 ou au +3,3 V (si "sortie inversee" est cochee).
//   GPIO0       : bouton (a la masse) qui relance le point d'acces WiFi.
//                 Ne pas l'appuyer a la mise sous tension (mode flash).
//   GPIO2       : LED de l'ESP-01S (active a l'etat bas). Script en cours :
//                 suit la sortie OOK. Script arrete : un flash toutes les
//                 2 s, deux flashs si le point d'acces WiFi est actif.
//   GPIO1 (TX)  : traces de debug (115200 bauds), emission seule ; ou, si
//                 l'option est cochee, tonalite (signal carre, 800 Hz par
//                 defaut) emise en meme temps que la manipulation. Un filtre
//                 RC a deux etages en fait un pseudo-sinus. Les traces serie
//                 sont alors coupees.
// ---------------------------------------------------------------------------
#define CHIP_NAME   "ESP-01"
#define PIN_KEY     3
#define PIN_BUTTON  0
#define PIN_LED     2
#define LED_ACTIVE_LOW  1
#define PIN_TONE    1       // TXD
#define HAS_RGB     0
#define HAS_SLEEP   0

#elif defined(CONFIG_IDF_TARGET_ESP32C3)
// ---------------------------------------------------------------------------
// Broches communes au module ESP32-C3-MINI-1 et a la carte Waveshare
// ESP32-C3-Zero : meme binaire pour les deux (GPIO2, GPIO8 et GPIO9 sont lues
// au demarrage, GPIO18/19 = USB, GPIO20/21 = UART0 et GPIO6/7 sur le
// connecteur d'extension X2)
//   GPIO4       : sortie OOK ou PTT (vers la grille du 2N7002, rappel 100 k
//                 a la masse comme sur l'ESP-01) : sortie en drain ouvert (X4-2)
//   GPIO1       : meme signal que GPIO4, en parallele : commande du MOS canal P
//                 de la sortie OOK par tension positive (X1-2, 5 a 16 V),
//                 pour manipuler l'alimentation ou la polarisation d'un etage
//   GPIO5       : tonalite (LEDC, signal carre), option
//   GPIO3       : LED de manipulation (active a l'etat haut)
//   GPIO10      : LED RGB adressable (WS2812 / SK6812, version 3,3 V) :
//                 suit la manipulation, ou etat de la balise (LED de la
//                 C3-Zero). Ordre des couleurs V-R-B (WS2812B standard).
//                 Alimentee en permanence par le 3,3 V (WS2812B-2020-V6 :
//                 moins de 1 uA eteinte, inutile de la couper).
//   Connecteur d'extension X2 (reserves) : X2-3 SPARE1 = GPIO21 (TX0),
//   X2-4 SPARE2 = GPIO20 (RX0), X2-5 SPARE3 = GPIO6 (prevue pour le 1PPS
//   d'un GPS), X2-6 SPARE4 = GPIO7
//   GPIO9       : bouton BOOT (a la masse) : relance le point d'acces.
//                 Ne pas l'appuyer a la mise sous tension (mode programmation).
//   GPIO0       : mesure de la tension d'alimentation (ADC1), pont
//                 1 M / 150 k depuis l'entree 5-18 V (avant la diode)
//   USB (GPIO18/19) : programmation et traces de debug
// ---------------------------------------------------------------------------
#define PIN_KEY     4
#define PIN_KEY2    1       // sortie OOK par tension positive (X1), comme PIN_KEY
#define PIN_TONE    5
#define PIN_LED     3
#define LED_ACTIVE_LOW  0
#define PIN_BUTTON  9
#define CHIP_NAME   "ESP32-C3"
#define PIN_RGB     10
// #define PIN_RGB_PWR 7    // alimentation de la LED RGB par un GPIO (abandonne :
                            // LED alimentee en permanence par le 3,3 V)
#define PIN_VIN     0       // tension d'alimentation (commenter si pas de pont)
#define VIN_RATIO   ((1000.0 + 150.0) / 150.0)      // pont R10 / R11
#define HAS_RGB     1
#ifdef DIAG_BOOT
#define HAS_SLEEP   0       // firmware de diagnostic : jamais de sommeil
#else
#define HAS_SLEEP   1
#endif

#else
#error "Carte non prevue : ESP8266 (ESP-01) ou ESP32-C3"
#endif

// #define KEYER_DEBUG     // ou -D KEYER_DEBUG dans build_flags

#ifdef KEYER_DEBUG
    #define DPRINT(...)   Serial.print(__VA_ARGS__)
    #define DPRINTLN(...) Serial.println(__VA_ARGS__)
    #define DPRINTF(...)  Serial.printf(__VA_ARGS__)
#else
    #define DPRINT(...)
    #define DPRINTLN(...)
    #define DPRINTF(...)
#endif

// ---------------------------------------------------------------------------
// Configuration (fichier /config.txt, une ligne "cle=valeur" par parametre ;
// ESP32-C3 : aussi depuis la page de flash web, via la NVS)
// ---------------------------------------------------------------------------
typedef struct {
    char     callsign[12];      // indicatif (format OPERA pour OPERA/TWIST)
    char     locator[11];       // locator (TWIST long, $_LOC)
    bool     key_invert;        // sortie active a l'etat bas
    bool     led;               // LED de l'ESP-01S utilisee (quelques mA allumee)
    bool     tone;              // tonalite sur TXD pendant la manipulation
    uint16_t tone_freq;         // frequence de la tonalite (Hz)
    bool     ptt_mode;          // GPIO3 = PTT pendant toute l'emission (sinon manipulation)
    uint16_t ptt_lead;          // PTT : delai avant le 1er element (ms)
    uint16_t ptt_tail;          // PTT : maintien apres le dernier element (ms)
    bool     rgb;               // LED RGB (ESP32-C3)
    bool     rgb_key;           // LED RGB : suit la manipulation quand le script tourne
    bool     sleep;             // sommeil leger pendant les DELAY et a l'arret (ESP32-C3)
    bool     autorun;           // lancer le script au demarrage
    char     ap_ssid[33];
    char     ap_pass[64];       // vide ou >= 8 caracteres
    uint16_t ap_minutes;        // duree du point d'acces (0 = permanent)
} config_t;

extern config_t config;

void configDefaults();
bool configSet(const String &key, const String &value);    // false si cle inconnue
extern const char fw_version[];                 // KEYER_VERSION, seule dans sa chaine
extern const char fw_date[];                    // __DATE__ de la compilation
bool configRead();
bool configWrite();

// ---------------------------------------------------------------------------
// Manipulateur (keyer.cpp)
// ---------------------------------------------------------------------------
void keyerSetup();
void keyOut(bool on);                           // element manipule (sortie OOK, LED, tonalite)
void keyIdle();                                 // tout au repos (GPIO3, LED, tonalite)
void ledSet(bool on);                           // LED (si autorisee dans la config)
void toneSetup();                               // applique l'option tonalite (TXD)
#define TONE_DIGITAL_HZ 1500                    // tonalite OPERA / TWIST sans ton dans le MODE
void rgbKeyRefresh();                           // couleur de l'element en cours apres un changement du point d'acces
// Mode en cours, pour la couleur de la LED RGB pendant la manipulation
enum { KM_NONE, KM_CW, KM_OPERA, KM_TWIST_S, KM_TWIST_L };
void keyerLedMode(uint8_t m);                   // appele par le MODE du script
void keyerToneFreq(uint16_t hz);                // tonalite du MODE en cours (Hz), 0 = configuration
float supplyVoltage();                          // tension d'alimentation (V), < 0 si non mesurable
#ifdef DIAG_BOOT
void diagStep(uint8_t n);                       // derniere etape atteinte (survit au reset)
#define DIAG(n) diagStep(n)
#else
#define DIAG(n)
#endif
#if HAS_RGB
#define RGB_LEVEL 24                            // luminosite (0..255) : discrete et econome
void rgbSet(uint8_t r, uint8_t g, uint8_t b);   // alimente la LED si besoin
void rgbWrite(uint8_t r, uint8_t g, uint8_t b); // ecriture directe (timings WS2812B-2020-V6)
bool rgbKeyMode();                              // la manipulation pilote la LED RGB
#endif
bool keyerBusy();                               // emission en cours
void keyerStop();                               // arret immediat, sortie au repos
bool keyerCW(const char *text, uint16_t wpm);   // false si deja occupe
bool keyerWords(const uint32_t *words, int nb, uint16_t period_ms);
bool keyerTune(uint32_t ms);                    // porteuse continue
void keyerCwBreak();                            // DELAY : un espace CW suivant vaudra 7 unites
uint32_t keyerTxCount();                        // nombre d'emissions lancees

// ---------------------------------------------------------------------------
// Encodeurs OPERA / TWIST (opera.cpp, twist.cpp)
// ---------------------------------------------------------------------------
#define OPERA_WORDS     8       // 239 chips
#define OPERA_CHIPS     239     // chips d'une emission OPERA ($_FRAME)
#define KEYER_MAX_WORDS 11      // TWIST long : 321 chips
int  operaPeriod(const char *name);             // "OPERA05", "05"... -> ms, 0 si inconnu
bool operaEncode(const char *call, uint32_t *buf);                          // true si OK
int  twistEncode(bool long_frame, const char *msg, uint32_t *buf, int max); // nb de mots, -1 si erreur

// ---------------------------------------------------------------------------
// Script (script.cpp)
// ---------------------------------------------------------------------------
#define SCRIPT_MAX 4096
bool scriptLoad();                              // /script.txt -> RAM
bool scriptSave(const char *text);
const char *scriptText();
bool scriptCheck(const char *text, char *err, size_t errlen);   // verification seule
void scriptStart();
void scriptStop();
void scriptLoop();
bool scriptRunning();
bool scriptInError();                           // arrete sur une erreur
uint32_t scriptIdleMs();                        // ms pendant lesquelles rien n'est a faire (sommeil)
int  scriptLine();                              // ligne en cours (1..)
const char *scriptStatus();                     // texte d'etat / derniere erreur
const char *scriptLastTx();                     // dernier message emis

// ---------------------------------------------------------------------------
// WiFi + pages HTTP (web.cpp)
// ---------------------------------------------------------------------------
void webSetup();
void webLoop();
void apStart();
void apStop();
bool apActive();
uint32_t apRemaining();                         // secondes avant coupure (0 = permanent)

#endif
