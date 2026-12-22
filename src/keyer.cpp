/***************************************************************************

TWIST-Keyer - manipulateur OOK : CW, mots de chips OPERA/TWIST, porteuse.

Tout le cadencement se fait dans le Ticker (os_timer de l'ESP8266, en
contexte systeme et non en interruption : pas de risque pendant une ecriture
en flash). A chaque tick, un bit est emis ; quand le mot en cours est
epuise, le tick va chercher lui-meme le suivant, sans dependre de loop().

Format d'un mot (le meme que dans FbBalise) : le 1er element dans le bit 31,
puis les suivants, puis un bit "sentinelle" a 1 suivi de 0. Le mot est
decale d'un bit a chaque tick ; quand il vaut 0x80000000, il est epuise.

***************************************************************************/

#include "keyer.h"
#include <Ticker.h>
#if !defined(ESP8266)
#include "driver/gpio.h"
#include "esp32-hal-periman.h"      // perimanGetPinBusType() (LED RGB)
#endif

static Ticker ticker;

static volatile bool busy = false;
static volatile uint32_t sign = 0x80000000;     // mot en cours d'emission

static bool cw_after_char = false;      // dernier element emis : une lettre CW
static const char *cw_ptr = NULL;               // CW : caractere suivant
static char cw_text[256];

static uint32_t words[KEYER_MAX_WORDS];         // OPERA / TWIST
static volatile int words_nb = 0;
static volatile int words_pos = 0;

static bool tuning = false;
static uint32_t tune_end = 0;
static uint32_t tx_count = 0;

// Table morse (reprise de FbBalise) : de l'espace (0x20) a 'Z'.
// Lu de droite a gauche : 0 = ti, 1 = taa, le 1 de tete marque la fin.
static const uint8_t morse[] = {
    0,          // Espace
    0b1101011,  // !
    0b1010010,  // "
    0,          // #
    0b11001000, // $
    0,          // %
    0b100010,   // &
    0b1011110,  // '
    0b101101,   // (
    0b1101101,  // )
    0,          // *
    0b101010,   // +
    0b1110011,  // ,
    0b1100001,  // -
    0b1101010,  // .
    0b101001,   // /
    0b111111,   // 0
    0b111110,   // 1
    0b111100,   // 2
    0b111000,   // 3
    0b110000,   // 4
    0b100000,   // 5
    0b100001,   // 6
    0b100011,   // 7
    0b100111,   // 8
    0b101111,   // 9
    0b1000111,  // :
    0b1010101,  // ;
    0,          // <
    0b110001,   // =
    0,          // >
    0b1001100,  // ?
    0b1010110,  // @
    0b110,      // A
    0b10001,    // B
    0b10101,    // C
    0b1001,     // D
    0b10,       // E
    0b10100,    // F
    0b1011,     // G
    0b10000,    // H
    0b100,      // I
    0b11110,    // J
    0b1101,     // K
    0b10010,    // L
    0b111,      // M
    0b101,      // N
    0b1111,     // O
    0b10110,    // P
    0b11011,    // Q
    0b1010,     // R
    0b1000,     // S
    0b11,       // T
    0b1100,     // U
    0b11000,    // V
    0b1110,     // W
    0b11001,    // X
    0b11101,    // Y
    0b10011,    // Z
};

// Un caractere en mot de 32 bits : ti = 10, taa = 1110, puis 001 (fin de
// caractere : 3 unites de silence au total avec le 0 du dernier element).
// Espace : apres une lettre (deja suivie de ses 3 unites), 4 unites de plus,
// soit 7 entre deux mots ; dans tous les autres cas (apres un espace, un
// TUNE, un DELAY, une trame OPERA/TWIST, au demarrage), 7 unites entieres. Ainsi
// "A  B" donne 14 unites, et SEND "  " apres un TUNE aussi.
static bool isGap(char c) {
    c = toupper((unsigned char)c);
    if ((unsigned char)c < 0x20 || (unsigned char)c > 'Z') return true;
    return morse[c - 0x20] == 0;
}

static uint32_t charToMorse(char c, bool after_gap) {
    uint32_t code = 0;
    int len = 32;

    c = toupper((unsigned char)c);
    if ((unsigned char)c < 0x20 || (unsigned char)c > 'Z') c = ' ';   // inconnu -> espace

    uint8_t m = morse[c - 0x20];

    if (m == 0) {
        if (after_gap) {
            code = 0b00000001;                  // 7 unites
            len -= 8;
        }
        else {
            code = 0b00001;                     // 4 unites (+ 3 de fin de caractere)
            len -= 5;
        }
    }
    else {
        for (int i = 0 ; i < 8 ; i++) {
            if (m == 1) break;
            if (m & 1) {
                code = (code << 4) | 0b1110;    // taa
                len -= 4;
            }
            else {
                code = (code << 2) | 0b10;      // ti
                len -= 2;
            }
            m >>= 1;
        }
        code = (code << 3) | 1;                 // fin de caractere
        len -= 3;
    }
    if (len < 0) return 0x80000000;             // ne peut pas arriver avec la table
    return code << len;                         // cadre a gauche
}

void ledSet(bool on) {
    digitalWrite(PIN_LED, ((on && config.led) != LED_ACTIVE_LOW) ? HIGH : LOW);
}

static bool tone_on = false;
// Frequence choisie par le script (MODE ... <ton>), 0 = celle de la configuration
static uint16_t tone_script = 0;

void keyerToneFreq(uint16_t hz) { tone_script = hz; }

static uint16_t toneFreq() { return tone_script ? tone_script : config.tone_freq; }

#if defined(ESP8266)
// Tonalite sur TXD : signal carre produit par le generateur de forme d'onde
// du coeur ESP8266 (timer materiel, independant de loop() et du Ticker).
// Entre les elements, la broche n'est plus mise a 0 : elle garde un signal
// carre a 50 % a TONE_IDLE_FREQ, que le filtre RC a deux cellules (4,7 kohm /
// 47 nF, ~720 Hz chacune) lisse en une tension continue egale a la moitie de
// l'alimentation. La valeur moyenne ne change plus au debut et a la fin de
// chaque element : plus de claquement. 10 kHz : residu d'environ 1 % apres le
// filtre (-35 dB), hors de la bande audio de l'emetteur, pour une charge du
// processeur raisonnable (une interruption toutes les 50 us).
#define TONE_IDLE_FREQ 10000
static bool serial_off = false;

static void toneOut(bool on) {
    if (!config.tone || on == tone_on) return;
    tone_on = on;
    tone(PIN_TONE, on ? toneFreq() : TONE_IDLE_FREQ);
}

// Option tonalite : TXD passe de l'UART (traces) a la sortie audio, ou l'inverse
void toneSetup() {
    if (config.tone) {
        if (config.tone_freq < 100 || config.tone_freq > 5000) config.tone_freq = 800;
        if (!serial_off) {
            Serial.flush();
            Serial.end();
            serial_off = true;
        }
        pinMode(PIN_TONE, OUTPUT);
        if (!tone_on) tone(PIN_TONE, TONE_IDLE_FREQ);   // repos : mi-tension apres filtrage
    }
    else {
        if (serial_off) noTone(PIN_TONE);   // arrete aussi le signal de repos
        tone_on = false;
        if (serial_off) {
            Serial.begin(115200, SERIAL_8N1, SERIAL_TX_ONLY);
            serial_off = false;
        }
    }
}

#else
// ESP32 : tonalite par le peripherique LEDC sur une broche dediee (signal
// carre, rapport cyclique 50 %), independant du processeur. Pas de conflit
// avec les traces, qui passent par l'USB.
// Entre les elements, la broche n'est plus mise a 0 : elle garde un signal
// carre a 50 % mais a TONE_IDLE_FREQ, bien au-dessus du filtre RC de la carte
// (10 kohm / 22 nF, ~720 Hz), qui le lisse en une tension continue egale a la
// moitie de l'alimentation. La valeur moyenne ne change donc plus au debut et
// a la fin de chaque element : plus de saut de tension a travers le
// condensateur de liaison, donc plus de claquement. Seule la frequence change.
#define TONE_IDLE_FREQ 100000           // Hz ; residu ~1 % apres le filtre, inaudible
#define TONE_RES_BITS  8                // 80 MHz / 256 : jusqu'a 312 kHz
#define TONE_DUTY      128              // 128/256 = 50 %
static bool ledc_on = false;

static void toneOut(bool on) {
    if (!config.tone || on == tone_on) return;
    tone_on = on;
    ledcChangeFrequency(PIN_TONE, on ? toneFreq() : TONE_IDLE_FREQ, TONE_RES_BITS);
    ledcWrite(PIN_TONE, TONE_DUTY);
}

void toneSetup() {
    if (config.tone_freq < 100 || config.tone_freq > 5000) config.tone_freq = 800;
    if (config.tone) {
        if (!ledc_on) {
            ledcAttach(PIN_TONE, TONE_IDLE_FREQ, TONE_RES_BITS);
            ledc_on = true;
            tone_on = false;
        }
        if (!tone_on) ledcChangeFrequency(PIN_TONE, TONE_IDLE_FREQ, TONE_RES_BITS);
        ledcWrite(PIN_TONE, TONE_DUTY);     // repos : mi-tension apres filtrage
    }
    else {
        if (ledc_on) { ledcDetach(PIN_TONE); ledc_on = false; }
        tone_on = false;
        pinMode(PIN_TONE, OUTPUT);
        digitalWrite(PIN_TONE, LOW);
    }
}
#endif

#if HAS_RGB
// --------------------------------------------------------------------------
// LED RGB (ESP32-C3). Alimentee par PIN_RGB_PWR seulement quand elle doit
// s'allumer, et pendant toute une emission (rgb_hold) quand elle suit la
// manipulation. Apres la mise sous tension, 1 ms de stabilisation puis la
// couleur est reecrite (la LED repart eteinte).
// --------------------------------------------------------------------------
static bool rgb_hold = false;           // emission en cours : rester alimentee
static bool rgb_pwr = false;
static uint32_t rgb_cur = 0;            // couleur affichee (0 = eteinte)

// Ecriture d'une couleur (ordre V-R-B) avec les durees de la WS2812B-2020-V6 :
// T0H 220-380 ns, T1H, T0L et T1L 580 ns-1 us, periode >= 1,25 us.
// rgbLedWrite() du core Arduino envoie 400/800 ns pour un 0 et 800/400 ns pour
// un 1 : T0H trop long et T1L trop court pour la V6, qui lit alors des couleurs
// aleatoires (la LED des cartes C3-Zero, plus tolerante, s'en accommode).
// RMT a 10 MHz : durees en pas de 100 ns.
#define RGB_T0H 3       // 0 : 300 ns haut, 1000 ns bas
#define RGB_T0L 10
#define RGB_T1H 7       // 1 : 700 ns haut,  600 ns bas
#define RGB_T1L 6

void rgbWrite(uint8_t r, uint8_t g, uint8_t b) {
    // Canal RMT ouvert au premier appel, ou de nouveau si la broche a ete
    // reprise entre-temps (pinMode() la detache du RMT)
    if (perimanGetPinBusType(PIN_RGB) != ESP32_BUS_TYPE_RMT_TX) {
        if (!rmtInit(PIN_RGB, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000)) return;
    }
    rmt_data_t d[24];
    uint32_t grb = ((uint32_t)g << 16) | ((uint32_t)r << 8) | b;
    for (int i = 0; i < 24; i++) {
        bool one = grb & (1UL << (23 - i));
        d[i].level0 = 1;
        d[i].duration0 = one ? RGB_T1H : RGB_T0H;
        d[i].level1 = 0;
        d[i].duration1 = one ? RGB_T1L : RGB_T0L;
    }
    rmtWrite(PIN_RGB, d, 24, RMT_WAIT_FOR_EVER);    // la ligne reste ensuite au niveau bas (> 280 us : latch)
}

static void rgbPower(bool on) {
#ifdef PIN_RGB_PWR
    if (on == rgb_pwr) return;
    rgb_pwr = on;
    digitalWrite(PIN_RGB_PWR, on ? HIGH : LOW);
    if (on) {
        delayMicroseconds(1000);
        rgb_cur = 0xFFFFFFFF;           // forcer l'ecriture
    }
    else rgb_cur = 0;
#else
    rgb_pwr = true;
    (void)on;
#endif
}

void rgbSet(uint8_t r, uint8_t g, uint8_t b) {
    uint32_t c = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    if (c) rgbPower(true);
    if (rgb_pwr && c != rgb_cur) {
        rgbWrite(r, g, b);
        rgb_cur = c;
    }
    if (!c && !rgb_hold) rgbPower(false);
}

bool rgbKeyMode() {
    return config.rgb && config.rgb_key && scriptRunning();
}

// Element manipule : vert si le point d'acces est actif, bleu s'il est coupe
static bool rgb_lit = false;            // element en cours (LED allumee)
static uint8_t led_mode = KM_NONE;      // MODE du script en cours

void keyerLedMode(uint8_t m) { led_mode = m; }

// Couleur de chaque element : blanc si le WiFi (point d'acces) est actif,
// sinon celle du mode :
//   vert : CW   rouge : TWIST-S   orange : TWIST-L   bleu : OPERA
// (TUNE avant tout MODE : vert, comme une porteuse CW)
static void rgbKey(bool on) {
    rgb_lit = on;
    if (!rgbKeyMode()) return;
    if (!on) { rgbSet(0, 0, 0); return; }
    if (apActive()) { rgbSet(RGB_LEVEL, RGB_LEVEL, RGB_LEVEL); return; }
    switch (led_mode) {
    case KM_TWIST_S: rgbSet(RGB_LEVEL, 0, 0); break;
    case KM_TWIST_L: rgbSet(RGB_LEVEL, RGB_LEVEL / 3, 0); break;
    case KM_OPERA:   rgbSet(0, 0, RGB_LEVEL); break;
    default:         rgbSet(0, RGB_LEVEL, 0); break;
    }
}

// Point d'acces demarre ou arrete pendant un element (bouton pendant un
// TUNE, par exemple) : couleur mise a jour tout de suite, sans attendre
// l'element suivant.
void rgbKeyRefresh() {
    if (rgb_lit) rgbKey(true);
}

static void rgbTxBegin() {
    if (!rgbKeyMode()) return;
    rgb_hold = true;
    rgbPower(true);
}

static void rgbTxEnd() {
    if (!rgb_hold) return;
    rgb_hold = false;
    rgbSet(0, 0, 0);                    // eteinte, alimentation coupee
}
#else
static void rgbKey(bool) {}
void rgbKeyRefresh() {}
void keyerLedMode(uint8_t) {}
static void rgbTxBegin() {}
static void rgbTxEnd() {}
#endif

// --------------------------------------------------------------------------
// Tension d'alimentation (ESP32-C3 : pont diviseur sur PIN_VIN, ADC calibre)
// --------------------------------------------------------------------------
float supplyVoltage() {
#ifdef PIN_VIN
    uint32_t mv = 0;
    for (int i = 0 ; i < 8 ; i++) mv += analogReadMilliVolts(PIN_VIN);
    return (float)(mv / 8.0 * VIN_RATIO / 1000.0);
#else
    return -1;
#endif
}

// Sortie OOK / PTT (polarite de la config)
static void keyPin(bool on) {
    uint8_t level = (on != config.key_invert) ? HIGH : LOW;
    digitalWrite(PIN_KEY, level);
#ifdef PIN_KEY2
    digitalWrite(PIN_KEY2, level);      // sortie par tension positive, en parallele
#endif
}

// Element manipule (CW, chip, porteuse de TUNE) : la LED et la tonalite le
// suivent toujours ; GPIO3 aussi en mode manipulation. En mode PTT, GPIO3 reste
// active pendant toute l'emission (pttOut).
void keyOut(bool on) {
    if (!config.ptt_mode) keyPin(on);
    ledSet(on);
    toneOut(on);
    rgbKey(on);
}

static void pttOut(bool on) {
    if (config.ptt_mode) keyPin(on);
}

// Tout au repos (arret, changement de configuration)
void keyIdle() {
    keyPin(false);
    ledSet(false);
    toneOut(false);
}

// Deroulement d'une emission :
//   mode PTT : PTT actif -> delai ptt_lead -> elements -> delai ptt_tail -> PTT relache
//   mode manipulation : elements seuls
// ticker cadence les elements ; phase_ticker gere les delais PTT (deux Ticker
// distincts : on n'arme jamais un Ticker depuis son propre callback).
static Ticker phase_ticker;
static uint32_t elem_period = 0;        // 0 : porteuse (TUNE)
static uint32_t tune_ms = 0;

static void pttRelease() {
    pttOut(false);
    rgbTxEnd();
    busy = false;
}

// Fin des elements : fin de l'emission, ou maintien du PTT
static void endOfTx() {
    ticker.detach();
    keyOut(false);
    if (config.ptt_mode && config.ptt_tail) phase_ticker.once_ms(config.ptt_tail, pttRelease);
    else pttRelease();
}

// Appele a chaque element (CW) ou chip (OPERA/TWIST)
static void tick() {
    if (sign == 0x80000000) {           // mot epuise : suivant
        if (cw_ptr) {
            if (*cw_ptr) {
                char c = *cw_ptr++;
                sign = charToMorse(c, !cw_after_char);
                cw_after_char = !isGap(c);
            }
            else { endOfTx(); return; }
        }
        else {
            if (words_pos < words_nb) { sign = words[words_pos]; words_pos = words_pos + 1; }
            else { endOfTx(); return; }
        }
        if (sign == 0x80000000) { keyOut(false); return; }
    }
    keyOut(sign & 0x80000000);
    sign = sign << 1;
}

// Debut des elements (apres le delai PTT eventuel)
static void beginElements() {
    if (elem_period == 0) {             // TUNE : porteuse, fin geree par keyerBusy()
        tuning = true;
        tune_end = millis() + tune_ms;
        keyOut(true);
        return;
    }
    sign = 0x80000000;
    tick();                             // 1er element tout de suite
    if (busy) ticker.attach_ms(elem_period, tick);
}

static void startTx(uint32_t period_ms) {
    elem_period = period_ms;
    busy = true;
    ++tx_count;
    rgbTxBegin();
    if (config.ptt_mode) {
        pttOut(true);
        if (config.ptt_lead) { phase_ticker.once_ms(config.ptt_lead, beginElements); return; }
    }
    beginElements();
}

bool keyerCW(const char *text, uint16_t wpm) {
    if (busy) return false;
    if (wpm < 1) wpm = 1;
    strlcpy(cw_text, text, sizeof(cw_text));
    cw_ptr = cw_text;
    DPRINTF("CW %u wpm : %s\n", wpm, cw_text);
    startTx(1200 / wpm);                // duree d'un point (PARIS)
    return true;
}

bool keyerWords(const uint32_t *buf, int nb, uint16_t period_ms) {
    if (busy || nb <= 0 || nb > KEYER_MAX_WORDS) return false;
    memcpy(words, buf, nb * sizeof(uint32_t));
    words_nb = nb;
    words_pos = 0;
    cw_ptr = NULL;
    cw_after_char = false;              // un espace CW suivant vaudra 7 unites
    DPRINTF("Mots %d, chip %u ms\n", nb, period_ms);
    startTx(period_ms);
    return true;
}

// Porteuse continue (avec tonalite si l'option est active)
bool keyerTune(uint32_t ms) {
    if (busy) return false;
    tune_ms = ms;
    cw_after_char = false;
    startTx(0);
    return true;
}

// DELAY (script) : comme un TUNE, rompt la suite des lettres CW
void keyerCwBreak() {
    cw_after_char = false;
}

bool keyerBusy() {
    if (tuning && (int32_t)(millis() - tune_end) >= 0) {
        tuning = false;
        endOfTx();
    }
    return busy;
}

void keyerStop() {
    ticker.detach();
    phase_ticker.detach();
    tuning = false;
    cw_ptr = NULL;
    cw_after_char = false;
    words_nb = 0;
    words_pos = 0;
    sign = 0x80000000;
    keyIdle();
    rgbTxEnd();
    busy = false;
}

uint32_t keyerTxCount() {
    return tx_count;
}

void keyerSetup() {
#ifdef PIN_RGB_PWR
    pinMode(PIN_RGB_PWR, OUTPUT);
    digitalWrite(PIN_RGB_PWR, LOW);     // LED RGB non alimentee
#endif
    pinMode(PIN_LED, OUTPUT);
#if defined(ESP8266)
    keyIdle();                          // niveau de repos avant le passage en sortie
#else
    gpio_set_level((gpio_num_t)PIN_KEY, config.key_invert ? 1 : 0);    // idem (digitalWrite refuse avant pinMode)
#ifdef PIN_KEY2
    gpio_set_level((gpio_num_t)PIN_KEY2, config.key_invert ? 1 : 0);
#endif
#endif
    pinMode(PIN_KEY, OUTPUT);
#ifdef PIN_KEY2
    pinMode(PIN_KEY2, OUTPUT);
#endif
    keyIdle();
}
