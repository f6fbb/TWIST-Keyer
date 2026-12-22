/***************************************************************************

TWIST-Keyer - balise OOK minimale sur ESP-01 (ESP8266)

(C) Jean-Paul ROUBELAT F6FBB

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.

0.1.0 Version initiale

***************************************************************************/

#include "keyer.h"
#include <LittleFS.h>
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#else
#include <WiFi.h>
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "esp_system.h"
#include "soc/rtc_cntl_reg.h"
#include "nvs.h"
#endif

config_t config;

// --------------------------------------------------------------------------
// Version et date de compilation, chacune seule dans sa chaine : le script
// index.php de update.f6fbb.org les cherche avec strings + grep
// ("^[0-9]+.[0-9]+.[0-9]+$", premiere trouvee, et "Mmm jj aaaa").
// ESP32 : placees dans .rodata_custom_desc, juste apres l'en-tete de
// l'application (esp_app_desc_t), donc avant toute autre chaine "x.y.z" du
// framework (sa version 3.1.3 par exemple).
// --------------------------------------------------------------------------
#if defined(ESP8266)
#define FW_DESC
#else
#define FW_DESC __attribute__((section(".rodata_custom_desc"), used))
#endif
const char fw_version[] FW_DESC = KEYER_VERSION;
const char fw_date[] FW_DESC = __DATE__;

#if !defined(ESP8266)
// --------------------------------------------------------------------------
// Parametres deposes par la page de flash web (webflash/index.html) dans la
// partition NVS, espace de noms "webflash", une chaine par parametre, avec
// les memes cles que /config.txt (callsign, locator, sleep, ap_minutes...).
// Au demarrage, s'il y en a, chacun est passe a configSet(), la config est
// enregistree dans /config.txt, puis l'espace de noms est vide : les
// parametres ne servent qu'une fois, et les reglages faits ensuite par les
// pages HTTP ne sont pas ecrases au demarrage suivant.
// Une cle inconnue est ignoree (page plus recente que le firmware).
// --------------------------------------------------------------------------
#define WEBFLASH_NS "webflash"

static void flashConfigApply() {
    nvs_handle_t h;
    if (nvs_open(WEBFLASH_NS, NVS_READONLY, &h) != ESP_OK) return;     // rien (cas normal)
    int nb = 0, found = 0;
    nvs_iterator_t it = NULL;
    esp_err_t err = nvs_entry_find(NVS_DEFAULT_PART_NAME, WEBFLASH_NS, NVS_TYPE_STR, &it);
    while (err == ESP_OK) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        ++found;
        size_t len = 0;
        if (nvs_get_str(h, info.key, NULL, &len) == ESP_OK && len > 0 && len <= 256) {
            char val[256];
            nvs_get_str(h, info.key, val, &len);
            bool ok = configSet(String(info.key), String(val));
            DPRINTF("webflash : %s=%s%s\n", info.key, val, ok ? "" : " (cle inconnue)");
            if (ok) ++nb;
        }
        err = nvs_entry_next(&it);
    }
    nvs_release_iterator(it);
    nvs_close(h);
    if (nb) configWrite();
    if (found && nvs_open(WEBFLASH_NS, NVS_READWRITE, &h) == ESP_OK) {          // un seul usage
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
}
#endif

// --------------------------------------------------------------------------
// Configuration : /config.txt, une ligne "cle=valeur" par parametre
// (lisible et modifiable a la main, et plus leger qu'ArduinoJson)
// --------------------------------------------------------------------------

void configDefaults() {
    memset(&config, 0, sizeof(config));
    config.key_invert = false;
    config.autorun = true;
    config.led = true;
    config.tone = false;
    config.tone_freq = 800;
    config.ptt_mode = false;
    config.ptt_lead = 100;
    config.ptt_tail = 50;
    config.rgb = true;
    config.rgb_key = true;
    config.sleep = true;
#if defined(ESP8266)
    unsigned id = ESP.getChipId() & 0xFFFF;
#else
    unsigned id = (unsigned)((ESP.getEfuseMac() >> 32) & 0xFFFF);  // 2 derniers octets de la MAC
#endif
    snprintf(config.ap_ssid, sizeof(config.ap_ssid), "TWIST-Keyer-%04X", id);
    config.ap_pass[0] = '\0';           // acces libre par defaut
    config.ap_minutes = 10;
}

// Un parametre "cle=valeur" (fichier /config.txt ou page de flash web)
// Retourne false si la cle est inconnue.
bool configSet(const String &k, const String &v) {
    if      (k == "callsign")   strlcpy(config.callsign, v.c_str(), sizeof(config.callsign));
    else if (k == "locator")    strlcpy(config.locator, v.c_str(), sizeof(config.locator));
    else if (k == "key_invert") config.key_invert = (v.toInt() != 0);
    else if (k == "autorun")    config.autorun = (v.toInt() != 0);
    else if (k == "led")        config.led = (v.toInt() != 0);
    else if (k == "tone")       config.tone = (v.toInt() != 0);
    else if (k == "tone_freq")  config.tone_freq = v.toInt();
    else if (k == "ptt_mode")   config.ptt_mode = (v.toInt() != 0);
    else if (k == "ptt_lead")   config.ptt_lead = v.toInt();
    else if (k == "ptt_tail")   config.ptt_tail = v.toInt();
    else if (k == "rgb")        config.rgb = (v.toInt() != 0);
    else if (k == "rgb_key")    config.rgb_key = (v.toInt() != 0);
    else if (k == "sleep")      config.sleep = (v.toInt() != 0);
    else if (k == "ap_ssid")    strlcpy(config.ap_ssid, v.c_str(), sizeof(config.ap_ssid));
    else if (k == "ap_pass")    strlcpy(config.ap_pass, v.c_str(), sizeof(config.ap_pass));
    else if (k == "ap_minutes") config.ap_minutes = v.toInt();
    else return false;
    return true;
}

bool configRead() {
    File f = LittleFS.open("/config.txt", "r");
    if (!f) return false;
    while (f.available()) {
        String l = f.readStringUntil('\n');
        l.trim();
        int eq = l.indexOf('=');
        if (eq <= 0) continue;
        configSet(l.substring(0, eq), l.substring(eq + 1));
    }
    f.close();
    return true;
}

bool configWrite() {
    File f = LittleFS.open("/config.txt", "w");
    if (!f) return false;
    f.printf("callsign=%s\n", config.callsign);
    f.printf("locator=%s\n", config.locator);
    f.printf("key_invert=%d\n", config.key_invert);
    f.printf("autorun=%d\n", config.autorun);
    f.printf("led=%d\n", config.led);
    f.printf("tone=%d\n", config.tone);
    f.printf("tone_freq=%u\n", config.tone_freq);
    f.printf("ptt_mode=%d\n", config.ptt_mode);
    f.printf("ptt_lead=%u\n", config.ptt_lead);
    f.printf("ptt_tail=%u\n", config.ptt_tail);
    f.printf("rgb=%d\n", config.rgb);
    f.printf("rgb_key=%d\n", config.rgb_key);
    f.printf("sleep=%d\n", config.sleep);
    f.printf("ap_ssid=%s\n", config.ap_ssid);
    f.printf("ap_pass=%s\n", config.ap_pass);
    f.printf("ap_minutes=%u\n", config.ap_minutes);
    f.close();
    return true;
}

// --------------------------------------------------------------------------
// Bouton (BOOT) : active ou coupe le point d'acces WiFi, a chaque appui
// d'au moins 100 ms (une seule bascule par appui, il faut relacher)
// --------------------------------------------------------------------------

static void buttonLoop() {
    static uint32_t pressed = 0;
    static bool done = false;           // bascule deja faite pour cet appui
    if (digitalRead(PIN_BUTTON) == LOW) {
        if (pressed == 0) pressed = millis() | 1;
        else if (!done && millis() - pressed > 100) {
            done = true;
            if (apActive()) {
                DPRINTLN("Bouton : arret du point d'acces");
                apStop();
            }
            else {
                DPRINTLN("Bouton : point d'acces");
                apStart();
            }
        }
    }
    else { pressed = 0; done = false; }
}

// --------------------------------------------------------------------------
// LED quand le script ne tourne pas (en cours, keyOut() la pilote) :
// un flash de 50 ms toutes les 2 s, deux flashs si le point d'acces est actif
// --------------------------------------------------------------------------

#if defined(ESP8266)
static void ledLoop() {
    static bool was_running = false;
    static bool prev = false;
    if (scriptRunning()) { was_running = true; return; }
    if (was_running) { was_running = false; prev = false; ledSet(false); }
    uint32_t t = millis() % 2000;
    bool on = (t < 50) || (apActive() && t >= 200 && t < 250);
    if (on != prev) { prev = on; ledSet(on); }
}
#endif

#if HAS_RGB
// --------------------------------------------------------------------------
// LED RGB (ESP32-C3)
//   Script en cours, option "suit la manipulation" : pilotee par keyer.cpp
//   (a chaque element : blanc si le point d'acces est actif, sinon couleur
//   du mode : vert CW, rouge TWIST-S, orange TWIST-L, bleu OPERA).
//   Sinon : un flash de 40 ms toutes les 2 s, de la couleur de l'etat ;
//   un 2e flash blanc si le point d'acces est actif.
//     vert : script en cours   orange : arrete   rouge : arrete sur erreur
// La LED de manipulation (PIN_LED) suit toujours la sortie OOK.
// --------------------------------------------------------------------------
static void rgbLoop() {
    if (rgbKeyMode()) return;           // la manipulation pilote la LED
    uint8_t r = 0, g = 0, b = 0;
    if (config.rgb) {
        uint32_t t = millis() % 2000;
        if (t < 40) {
            if (scriptRunning()) g = RGB_LEVEL;
            else if (scriptInError()) r = RGB_LEVEL;
            else { r = RGB_LEVEL; g = RGB_LEVEL / 3; }
        }
        else if (apActive() && t >= 200 && t < 240) r = g = b = RGB_LEVEL;     // blanc : WiFi actif
    }
    rgbSet(r, g, b);
}

// ms jusqu'au prochain changement de la LED RGB (pour le sommeil)
static uint32_t rgbNextEdge() {
    if (!config.rgb || rgbKeyMode()) return UINT32_MAX;
    uint32_t t = millis() % 2000;
    static const uint16_t edges[] = {40, 200, 240, 2000};
    for (uint16_t e : edges) if (t < e) return e - t;
    return 1;
}
#endif

#if HAS_SLEEP
// --------------------------------------------------------------------------
// Sommeil leger (ESP32-C3, ~130 uA pour la puce) quand rien n'est a faire :
// pendant un DELAY, ou script arrete, et seulement point d'acces coupe et
// aucune emission en cours (le Ticker du manipulateur reste exact). Reveil
// par minuterie (fin du DELAY, prochain flash de la LED RGB) ou par le bouton.
// Les sorties sont figees (gpio_hold) pendant le sommeil.
// Pendant le sommeil, la liaison USB est coupee : decocher l'option pour
// suivre les traces de debug.
// --------------------------------------------------------------------------
static const gpio_num_t held[] = {(gpio_num_t)PIN_KEY, (gpio_num_t)PIN_TONE, (gpio_num_t)PIN_LED, (gpio_num_t)PIN_RGB
#ifdef PIN_KEY2
    , (gpio_num_t)PIN_KEY2
#endif
#ifdef PIN_RGB_PWR
    , (gpio_num_t)PIN_RGB_PWR
#endif
};

static void sleepLoop() {
    if (!config.sleep || apActive() || keyerBusy()) return;
    if (digitalRead(PIN_BUTTON) == LOW) return;         // appui en cours
    // Tonalite sans PTT : l'emetteur reste en emission pendant les pauses.
    // Le sommeil arrete le LEDC et fige la broche de tonalite a 0 ou 1 : la
    // tension de repos (mi-tension) changerait et ferait un claquement. En
    // mode PTT, l'emetteur est coupe pendant les pauses : sommeil permis.
    if (config.tone && !config.ptt_mode) return;
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
    // Carte reliee a un PC par l'USB : pas de sommeil. Le sommeil leger coupe
    // l'USB, le port COM apparaitrait et disparaitrait a chaque pause (page de
    // flash web, moniteur serie) ; la carte est alors alimentee par l'USB,
    // la consommation n'a pas d'importance. isPlugged() : trames USB recues
    // du PC dans les derniers instants.
    if (Serial.isPlugged()) return;
#endif
    uint32_t ms = scriptIdleMs();
    uint32_t e = rgbNextEdge();
    if (e < ms) ms = e;
    if (ms == UINT32_MAX) ms = 60000;                   // arrete, LED RGB inutilisee
    if (ms < 10) return;
    for (gpio_num_t p : held) gpio_hold_en(p);
    esp_sleep_enable_timer_wakeup((uint64_t)(ms - 2) * 1000ULL);
    gpio_wakeup_enable((gpio_num_t)PIN_BUTTON, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_light_sleep_start();
    for (gpio_num_t p : held) gpio_hold_dis(p);
}
#endif

#ifdef DIAG_BOOT
// --------------------------------------------------------------------------
// Diagnostic : la derniere etape atteinte est gardee en RAM RTC (non effacee
// par un redemarrage logiciel) ; a chaque demarrage, la cause et l'etape
// precedente sont ajoutees a /boot.log (20 dernieres lignes), puis affichees.
// Etapes : 1..8 demarrage du point d'acces, 20 boucle principale, 30 boucle
// depuis plus de 10 s.
// --------------------------------------------------------------------------
#include "esp_attr.h"
RTC_NOINIT_ATTR static uint32_t diag_magic;
RTC_NOINIT_ATTR static uint32_t diag_step;
#define DIAG_MAGIC 0xFBB0D1A6

void diagStep(uint8_t n) { diag_step = n; diag_magic = DIAG_MAGIC; }

static void diagBoot() {
    static const char *const why[] = {"inconnue", "mise sous tension", "broche externe",
        "logiciel", "plantage", "chien de garde (int)", "chien de garde (tache)",
        "chien de garde", "reveil", "sous-tension", "SDIO", "USB", "JTAG", "efuse",
        "micro-coupure", "CPU bloque"};
    int r = (int)esp_reset_reason();
    int step = (diag_magic == DIAG_MAGIC) ? (int)diag_step : -1;
    String log;
    File f = LittleFS.open("/boot.log", "r");
    if (f) { log = f.readString(); f.close(); }
    char line[80];
    snprintf(line, sizeof(line), "cause %d (%s), etape precedente %d\n",
             r, (r >= 0 && r < 16) ? why[r] : "?", step);
    log += line;
    int n = 0;
    for (int i = log.length() - 1; i >= 0; --i)
        if (log[i] == '\n' && ++n > 20) { log = log.substring(i + 1); break; }
    f = LittleFS.open("/boot.log", "w");
    if (f) { f.print(log); f.close(); }
    Serial.print("--- historique des demarrages (le plus recent en dernier) ---\n");
    Serial.print(log);
    Serial.print("---\n");
    diagStep(0);
}
#endif

void setup() {
    // Sortie OOK : elle reste en entree (etat fixe par la resistance de
    // rappel) jusqu'a la lecture de la polarite dans la config : pas de
    // manipulation parasite au demarrage. ESP-01 : GPIO3 est le RX de l'UART,
    // le port serie est ouvert en emission seule pour la laisser libre.
    configDefaults();
#ifdef DIAG_BOOT
    // Diagnostic : detecteur de sous-tension desactive, pour savoir si c'est
    // lui qui fait redemarrer la carte au demarrage du WiFi
    REG_WRITE(RTC_CNTL_BROWN_OUT_REG, 0);
    // Diagnostic : LED RGB blanche, puis 5 s pour laisser le PC ouvrir le port USB
    rgbWrite(16, 16, 16);
    Serial.begin(115200);
    for (int i = 5; i > 0; --i) { Serial.printf("TWIST-Keyer diag : %d\n", i); delay(1000); }
    rgbWrite(0, 0, 0);
#endif
#if defined(ESP8266)
    Serial.begin(115200, SERIAL_8N1, SERIAL_TX_ONLY);
#else
    Serial.begin(115200);               // USB
#endif

    pinMode(PIN_BUTTON, INPUT_PULLUP);
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, LED_ACTIVE_LOW ? HIGH : LOW);     // LED eteinte
#if HAS_RGB
    pinMode(PIN_RGB, OUTPUT);           // donnees au niveau bas : LED non alimentee
    digitalWrite(PIN_RGB, LOW);
#endif

    // Pas de WiFi tant qu'on ne le demande pas (ni connexion memorisee)
    WiFi.persistent(false);
    WiFi.mode(WIFI_OFF);

    DPRINTF("\nTWIST-Keyer %s (%s)\n", fw_version, fw_date);

#if defined(ESP8266)
    if (!LittleFS.begin()) {
        DPRINTLN("LittleFS : formatage");
        LittleFS.format();
        LittleFS.begin();
    }
#else
    bool fs_ok = LittleFS.begin(true);  // formate si besoin
    DPRINTLN(fs_ok ? "LittleFS : ok" : "LittleFS : ECHEC");
    (void)fs_ok;
#endif
#ifdef DIAG_BOOT
    diagBoot();
#endif
    if (!configRead()) configWrite();
#if !defined(ESP8266)
    flashConfigApply();                 // parametres de la page de flash web
#endif
    DPRINTLN("config : ok");
    keyerSetup();                       // sortie au repos, polarite de la config
    toneSetup();                        // tonalite (ESP-01 : TXD, traces coupees)
    scriptLoad();

    DPRINTLN("script : ok");
    webSetup();                         // point d'acces + pages
    DPRINTLN("web : ok");

    if (config.autorun) scriptStart();
}

void loop() {
#ifdef DIAG_BOOT
    DIAG(millis() > 15000 ? 30 : 20);
#endif
    webLoop();
    buttonLoop();
#if defined(ESP8266)
    ledLoop();
#endif
#if HAS_RGB
    rgbLoop();
#endif
    scriptLoop();
    keyerBusy();                        // fin de TUNE
#if HAS_SLEEP
    sleepLoop();
#endif
    delay(1);                           // laisse la main au systeme (economie)
}
