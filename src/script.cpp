/***************************************************************************

TWIST-Keyer - interpreteur de script (sous-ensemble de celui de FbBalise)

  # commentaire                    (jusqu'a la fin de la ligne)
  MODE CW <mots/min> [ton]         ton : frequence de la tonalite (Hz, 100
  MODE OPERA <OPERA05|05|1|...> [ton]   a 5000) pour ce mode, si l'option
  MODE TWIST <S|L|SHORT|LONG> [ton]     tonalite est cochee ; sans ton :
                                   CW = configuration, OPERA et
                                   TWIST = 1500 Hz
  SEND "texte"                     CW : texte ; OPERA : indicatif ;
                                   TWIST : indicatif [locator]
                                   variables $_CALL, $_LOC[ATOR][:n], $_LOOP,
                                   $_SPEED (vitesse CW, mots/min),
                                   $_VOLTAGE (tension d'alimentation, ex. 12.3)
                                   $(expression) : resultat d'un calcul,
                                   ex. $(ROUND($_VOLTAGE))
                                   suffixes des valeurs numeriques :
                                   :n = n decimales, ,c = point remplace
                                   par c (ex. $_VOLTAGE,V -> 12V3)
  DELAY <ms>                       silence
  TUNE <ms>                        porteuse continue
  LOOP [n] ... ENDLOOP             n tours, sans n : boucle infinie
  BREAK                            sort de la boucle LOOP en cours
  IF <cond> / ELSIF <cond> / ELSE / ENDIF

Expressions (comme FbBalise) : nombres (virgule ou point decimal), $_LOOP
(numero du tour de la boucle la plus proche, a partir de 1), $_SPEED
(vitesse CW en cours), $_VOLTAGE (tension d'alimentation en volts), $_FRAME
(duree d'une emission du MODE OPERA ou TWIST en cours, en ms), fonctions
RND(n) INT(x) ROUND(x) ABS(x) MIN(a;b) MAX(a;b), DOT(v) (duree d'un point
CW a v mots/min, en ms, ex. DOT($_SPEED)), operateurs * / % + -,
comparaisons < <= > >= = == != <>, logique & | ^, parentheses. Une
expression avec des espaces doit etre entre parentheses :
    IF ($_LOOP % 3 = 0)
    DELAY (1000 * $_LOOP)

Pas de variables utilisateur (SET) ni de DELAY UNTIL : TWIST-Keyer n'a pas
de source d'heure. A la fin du script, il recommence au debut.

Les mots-cles sont reconnus sur leurs 4 premieres lettres, comme dans
FbBalise (DELAY, ENDLOOP...).

Execution (comme FbBalise) : une seule pile pour LOOP et IF. Une ligne
dans un bloc "saute" (branche IF fausse, apres BREAK) n'est pas executee,
mais LOOP/ENDLOOP/IF/ENDIF y sont quand meme empiles/depiles pour garder
la structure.

***************************************************************************/

#include "keyer.h"
#include "twist.h"                      // TWIST_SHORT_CHIPS, TWIST_LONG_CHIPS, TWIST_CHIP_MS
#include <LittleFS.h>
#include <math.h>

#define SCRIPT_LINE_MAX    200
#define ARGS_MAX    6
#define STACK_MAX   12
#define IDLE_MAX    5000        // lignes de suite sans rien emettre : arret

enum { M_NONE, M_CW, M_OPERA, M_TWIST };
enum { F_LOOP, F_IF };

typedef struct {
    uint8_t type;           // F_LOOP / F_IF
    bool skip;              // lignes du bloc sautees
    bool ifdone;            // IF : une branche a deja ete executee
    const char *start;      // LOOP : debut de la ligne qui suit LOOP
    int  line;              // LOOP : numero de cette ligne
    int  count;             // LOOP : tours restants (0 = infini)
    int  nb;                // LOOP : numero du tour en cours ($_LOOP)
} frame_t;

static char *script = NULL;

static bool running = false;
static const char *pos = NULL;          // debut de la prochaine ligne
static int  line_nb = 0;                // numero de la prochaine ligne
static int  cur_line = 0;               // ligne en cours d'execution
static frame_t stack[STACK_MAX];
static int  nstack = 0;
static uint32_t idle_lines = 0;

static uint8_t  mode = M_NONE;
static uint16_t cw_wpm = 20;
static uint16_t op_period = 128;
static bool     tw_long = false;

static bool     waiting = false;        // DELAY en cours
static uint32_t wait_end = 0;

static bool     checking = false;       // verification : rien n'est emis
static int      check_loops = 0;        // verification : profondeur de LOOP

static char status[96] = "Arrêté";
static char last_tx[64] = "";

// --------------------------------------------------------------------------
// Fichier
// --------------------------------------------------------------------------

/*static const char DEFAULT_SCRIPT[] PROGMEM =
    "# TWIST-Keyer : exemple de script\n"
    "LOOP\n"
    "  MODE CW 20\n"
    "  SEND \"VVV DE $_CALL $_LOC\"\n"
    "  DELAY 2000\n"
    "  IF ($_LOOP % 3 = 0)          # OPERA un tour sur trois\n"
    "    MODE OPERA OPERA05\n"
    "    SEND \"$_CALL\"\n"
    "    DELAY 2000\n"
    "  ENDIF\n"
    "  MODE TWIST L\n"
    "  SEND \"$_CALL\"\n"
    "  DELAY 30000\n"
    "ENDLOOP\n";*/

static const char DEFAULT_SCRIPT[] PROGMEM =
    "# TWIST-Keyer : default script\n"
    "MODE CW 15\n"
    "LOOP\n"
    "  IF ($_LOOP % 4 = 0)  # TWIST après 3xCW\n"
    "    MODE TWIST L\n"
    "    SEND \"$_CALL\"\n"
    "    MODE CW 15\n"
    "    SEND \"  \"\n"
    "    TUNE 16630\n"
    "  ELSE\n"
    "    LOOP 2\n"
    "      SEND \"$_CALL $_LOC  \"\n"
    "    ENDLOOP\n"
    "    TUNE 32000\n"
    "  ENDIF\n"
    "  SEND \"  \"\n"
    "ENDLOOP\n";

static bool allocScript() {
    if (!script) script = (char *) malloc(SCRIPT_MAX + 1);
    return script != NULL;
}

bool scriptLoad() {
    if (!allocScript()) return false;
    File f = LittleFS.open("/script.txt", "r");
    if (!f) {
        strncpy_P(script, DEFAULT_SCRIPT, SCRIPT_MAX);
        script[SCRIPT_MAX] = '\0';
        return false;
    }
    size_t n = f.readBytes(script, SCRIPT_MAX);
    script[n] = '\0';
    f.close();
    return true;
}

bool scriptSave(const char *text) {
    if (!allocScript()) return false;
    strlcpy(script, text, SCRIPT_MAX + 1);
    File f = LittleFS.open("/script.txt", "w");
    if (!f) return false;
    size_t n = strlen(script);
    bool ok = (f.write((const uint8_t *)script, n) == n);
    f.close();
    return ok;
}

const char *scriptText() {
    return script ? script : "";
}

// --------------------------------------------------------------------------
// Erreurs
// --------------------------------------------------------------------------

static char *err_buf = NULL;            // erreur de la ligne en cours
static size_t err_len = 0;
static bool err_set = false;

static bool fail(const char *fmt, const char *arg = "") {
    if (err_set) return false;          // garder la 1re erreur
    err_set = true;
    if (err_buf && err_len) {
        int k = cur_line ? snprintf(err_buf, err_len, "Ligne %d : ", cur_line) : 0;
        if (k >= 0 && (size_t)k < err_len) snprintf(err_buf + k, err_len - k, fmt, arg);
    }
    return false;
}

// --------------------------------------------------------------------------
// Expressions (grammaire de FbBalise, expression.cpp)
// --------------------------------------------------------------------------

static const char *ex;                  // position de lecture

static int curLoop() {
    for (int i = nstack - 1 ; i >= 0 ; i--) {
        if (stack[i].type == F_LOOP) return stack[i].nb;
    }
    return -1;
}

static void skipSp() {
    while (*ex == ' ' || *ex == '\t') ex++;
}

static double exBool();

static double exVariable() {            // apres le '$'
    if (*ex != '_') { fail("variable inconnue (pas de SET sur TWIST-Keyer)"); return 0; }
    ex++;
    char name[10];
    int n = 0;
    while (isalnum((unsigned char)*ex)) {
        if (n < 9) name[n++] = toupper((unsigned char)*ex);
        ex++;
    }
    name[n] = '\0';
    if (strncmp(name, "LOO", 3) == 0) {
        if (checking) {
            if (check_loops == 0) return fail("$_LOOP hors d'une boucle LOOP"), 0;
            return 1;
        }
        int c = curLoop();
        if (c < 0) return fail("$_LOOP hors d'une boucle LOOP"), 0;
        return c;
    }
    if (strncmp(name, "SPE", 3) == 0) return cw_wpm;
    if (strncmp(name, "FRA", 3) == 0) {
        // $_FRAME : duree d'une emission (ms) dans le MODE en cours, chips x
        // duree d'un chip, exactement ce que le manipulateur emet
        if (mode == M_OPERA) return (double)OPERA_CHIPS * op_period;
        if (mode == M_TWIST) return (double)(tw_long ? TWIST_LONG_CHIPS : TWIST_SHORT_CHIPS) * TWIST_CHIP_MS;
        return fail("$_FRAME : MODE OPERA ou TWIST nécessaire avant"), 0;
    }
    if (strncmp(name, "VOL", 3) == 0) {
        float v = supplyVoltage();
        if (v < 0) return fail("$_VOLTAGE : pas de mesure de tension sur cette carte"), 0;
        return checking ? 12 : v;
    }
    fail("variable $_%s inconnue", name);
    return 0;
}

static double exFunction() {
    char name[8];
    int n = 0;
    while (isalpha((unsigned char)*ex)) {
        if (n < 7) name[n++] = toupper((unsigned char)*ex);
        ex++;
    }
    name[n] = '\0';
    skipSp();
    static const char *const fn[] = {"RND", "INT", "ROUND", "ABS", "MIN", "MAX", "DOT"};
    const int nfn = sizeof(fn) / sizeof(fn[0]);
    int f = 0;
    while (f < nfn && strcmp(name, fn[f]) != 0) f++;
    if (f == nfn || *ex != '(') return fail("fonction %s inconnue", name), 0;
    ex++;
    double a = exBool(), b = 0;
    skipSp();
    if (f == 4 || f == 5) {             // MIN, MAX
        if (*ex != ';') return fail("%s demande 2 arguments (a; b)", name), 0;
        ex++;
        b = exBool();
        skipSp();
    }
    if (*ex != ')') return fail("')' manquante après %s", name), 0;
    ex++;
    switch (f) {
    case 0:  return checking ? 0 : a * (double)random(1000000) / 1000000.0;
    case 1:  return trunc(a);
    case 2:  return round(a);
    case 3:  return fabs(a);
    case 4:  return (a < b) ? a : b;
    case 5:  return (a > b) ? a : b;
    default:                            // DOT(v) : comme le manipulateur, 1200 / v
        if (a < 1 || a > 200) return fail("DOT : vitesse invalide (1 à 200 mots/min)"), 0;
        return (double)(1200 / (uint16_t)a);    // division entiere, comme keyerCW()
    }
}

static double exTerm() {
    skipSp();
    bool neg = false;
    if (*ex == '+') ex++;
    else if (*ex == '-') { neg = true; ex++; }
    skipSp();
    double a = 0;
    if (*ex == '(') {
        ex++;
        a = exBool();
        skipSp();
        if (*ex != ')') return fail("')' manquante"), 0;
        ex++;
    }
    else if (isdigit((unsigned char)*ex) || *ex == '.' || *ex == ',') {
        char num[24];
        int n = 0;
        while ((isdigit((unsigned char)*ex) || *ex == '.' || *ex == ',') && n < 23) {
            num[n++] = (*ex == ',') ? '.' : *ex;
            ex++;
        }
        num[n] = '\0';
        a = atof(num);
    }
    else if (*ex == '$') {
        ex++;
        a = exVariable();
    }
    else if (isalpha((unsigned char)*ex)) {
        a = exFunction();
    }
    else return fail("valeur attendue"), 0;
    return neg ? -a : a;
}

static double exMul() {
    double a = exTerm();
    for (;;) {
        skipSp();
        char c = *ex;
        if (c == '*') { ex++; a *= exTerm(); }
        else if (c == '/') { ex++; double b = exTerm(); if (b == 0) return fail("division par 0"), 0; a /= b; }
        else if (c == '%') { ex++; double b = exTerm(); if (b == 0) return fail("modulo par 0"), 0; a = fmod(a, b); }
        else return a;
    }
}

static double exAdd() {
    double a = exMul();
    for (;;) {
        skipSp();
        if (*ex == '+') { ex++; a += exMul(); }
        else if (*ex == '-') { ex++; a -= exMul(); }
        else return a;
    }
}

static double exComp() {
    double a = exAdd();
    for (;;) {
        skipSp();
        if (ex[0] == '<' && ex[1] == '=') { ex += 2; a = (a <= exAdd()); }
        else if (ex[0] == '<' && ex[1] == '>') { ex += 2; a = (a != exAdd()); }
        else if (ex[0] == '<') { ex++; a = (a < exAdd()); }
        else if (ex[0] == '>' && ex[1] == '=') { ex += 2; a = (a >= exAdd()); }
        else if (ex[0] == '>') { ex++; a = (a > exAdd()); }
        else if (ex[0] == '!') { ex += (ex[1] == '=') ? 2 : 1; a = (a != exAdd()); }
        else if (ex[0] == '=') { ex += (ex[1] == '=') ? 2 : 1; a = (a == exAdd()); }
        else return a;
    }
}

static double exBool() {
    double a = exComp();
    for (;;) {
        skipSp();
        if (*ex == '&') { ex++; double b = exComp(); a = (a != 0 && b != 0); }
        else if (*ex == '|') { ex++; double b = exComp(); a = (a != 0 || b != 0); }
        else if (*ex == '^') { ex++; double b = exComp(); a = ((long)a ^ (long)b); }
        else return a;
    }
}

// Evalue une expression complete ; false en cas d'erreur
static bool evaluate(const char *s, double &val) {
    ex = s;
    val = exBool();
    if (err_set) return false;
    skipSp();
    if (*ex) return fail("expression incorrecte : %s", ex);
    return true;
}

// Nombre >= 0 (expression autorisee)
static bool getNumber(const char *s, uint32_t &val) {
    double d;
    if (!evaluate(s, d)) return false;
    if (d < 0 || d > 4.0e9) return fail("valeur hors limites (%s)", s);
    val = (uint32_t)(d + 0.5);
    return true;
}

// --------------------------------------------------------------------------
// Analyse d'une ligne
// --------------------------------------------------------------------------

// Copie la ligne commencant en *src dans buf (sans commentaire ni fin de
// ligne) et avance *src au debut de la ligne suivante.
static void getLine(const char **src, char *buf, size_t len) {
    const char *p = *src;
    size_t n = 0;
    bool quote = false, comment = false;
    while (*p && *p != '\n') {
        char c = *p++;
        if (c == '\r') continue;
        if (c == '"') quote = !quote;
        if (c == '#' && !quote) comment = true;
        if (!comment && n < len - 1) buf[n++] = c;
    }
    if (*p == '\n') p++;
    buf[n] = '\0';
    *src = p;
}

// Decoupe en arguments : un texte entre guillemets (sans les guillemets)
// ou une expression entre parentheses (espaces compris) compte pour un seul
// argument. Renvoie le nombre d'arguments, -1 si parenthese non fermee.
static int splitArgs(char *buf, char **args) {
    int n = 0;
    char *p = buf;
    while (*p && n < ARGS_MAX) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (*p == '"') {
            args[n++] = ++p;
            while (*p && *p != '"') p++;
        }
        else {
            args[n++] = p;
            int depth = 0;
            while (*p && (depth > 0 || (*p != ' ' && *p != '\t'))) {
                if (*p == '(') depth++;
                else if (*p == ')') depth--;
                p++;
            }
            if (depth > 0) return -1;
        }
        if (*p) *p++ = '\0';
    }
    return n;
}

static bool isKeyword(const char *word, const char *kw) {
    return strlen(word) >= 4 ? strncasecmp(word, kw, 4) == 0 : strcasecmp(word, kw) == 0;
}

// Valeur numerique d'un SEND, suivie des suffixes facultatifs de FbBalise :
//   :n  n decimales (ex. $_VOLTAGE:2 -> 12.30)
//   ,c  le point decimal remplace par c (ex. $_VOLTAGE,V -> 12V3)
// Sans :n, format par defaut def (NULL = "%g"). *src avance apres les suffixes.
static size_t putNumber(const char **src, double v, const char *def, char *dst, size_t len) {
    const char *s = *src;
    int prec = -1;
    char sep = '\0';
    if (*s == ':' && isdigit((unsigned char)s[1])) {
        prec = 0;
        s++;
        while (isdigit((unsigned char)*s)) prec = prec * 10 + (*s++ - '0');
        if (prec > 6) prec = 6;
    }
    if (*s == ',' && s[1]) {
        sep = s[1];
        s += 2;
    }
    *src = s;
    char num[24];
    if (prec >= 0) snprintf(num, sizeof(num), "%.*f", prec, v);
    else snprintf(num, sizeof(num), def ? def : "%g", v);
    if (sep) {
        char *d = strchr(num, '.');
        if (d) *d = sep;
    }
    return strlcpy(dst, num, len);
}

// Texte du SEND avec les variables remplacees
static bool expand(const char *src, char *dst, size_t len) {
    size_t n = 0;
    while (*src && n < len - 1) {
        if (strncasecmp(src, "$_CALL", 6) == 0) {
            src += 6;
            while (isalpha((unsigned char)*src)) src++;
            n += strlcpy(dst + n, config.callsign, len - n);
        }
        else if (strncasecmp(src, "$_LOC", 5) == 0) {
            src += 5;
            while (isalpha((unsigned char)*src)) src++;     // $_LOCATOR
            size_t prec = 6;
            if (*src == ':') {
                prec = 0;
                src++;
                while (isdigit((unsigned char)*src)) prec = prec * 10 + (*src++ - '0');
            }
            char loc[11];
            strlcpy(loc, config.locator, (prec < sizeof(loc)) ? prec + 1 : sizeof(loc));
            n += strlcpy(dst + n, loc, len - n);
        }
        else if (strncasecmp(src, "$_SPEED", 7) == 0) {
            src += 7;
            n += putNumber(&src, cw_wpm, "%.0f", dst + n, len - n);
        }
        else if (strncasecmp(src, "$_VOLT", 6) == 0) {
            src += 6;
            while (isalpha((unsigned char)*src)) src++;     // $_VOLTAGE
            float v = supplyVoltage();
            if (v < 0) return fail("$_VOLTAGE : pas de mesure de tension sur cette carte");
            n += putNumber(&src, checking ? 12.3 : v, "%.1f", dst + n, len - n);
        }
        else if (strncasecmp(src, "$_LOOP", 6) == 0) {
            src += 6;
            int c = checking ? (check_loops ? 1 : -1) : curLoop();
            if (c < 0) return fail("$_LOOP hors d'une boucle LOOP");
            n += putNumber(&src, c, "%.0f", dst + n, len - n);
        }
        else if (src[0] == '$' && src[1] == '(') {
            // $(expression) : resultat d'un calcul, comme FbBalise
            const char *p = src + 2;
            int depth = 1;
            while (*p && depth) {
                if (*p == '(') depth++;
                else if (*p == ')') depth--;
                if (depth) p++;
            }
            if (!*p) return fail("')' manquante dans $( )");
            char exbuf[SCRIPT_LINE_MAX];
            size_t el = p - (src + 2);
            if (el >= sizeof(exbuf)) el = sizeof(exbuf) - 1;
            memcpy(exbuf, src + 2, el);
            exbuf[el] = '\0';
            double v;
            if (!evaluate(exbuf, v)) return false;
            src = p + 1;
            n += putNumber(&src, v, NULL, dst + n, len - n);
        }
        else {
            dst[n++] = *src++;
        }
        if (n >= len) n = len - 1;
    }
    dst[n] = '\0';
    return true;
}

// Execute (ou verifie, si checking) une commande simple.
// *started = true si une emission ou un delai a ete lance.
static bool execCommand(int argc, char **args, bool *started) {
    *started = false;
    const char *cmd = args[0];

    if (isKeyword(cmd, "MODE")) {
        if (argc < 3 || argc > 4) return fail("MODE : nombre d'arguments");
        uint32_t hz = 0;                // tonalite du mode, 0 = configuration
        if (argc == 4) {
            if (!getNumber(args[3], hz)) return false;
            if (hz < 100 || hz > 5000) return fail("tonalité invalide (%s), 100 à 5000 Hz", args[3]);
        }
        if (strcasecmp(args[1], "CW") == 0) {
            uint32_t v;
            if (!getNumber(args[2], v)) return false;
            if (v < 1 || v > 200) return fail("vitesse CW invalide (%s)", args[2]);
            mode = M_CW;
            cw_wpm = v;
        }
        else if (strcasecmp(args[1], "OPERA") == 0) {
            int p = operaPeriod(args[2]);
            if (!p) return fail("vitesse OPERA inconnue (%s)", args[2]);
            mode = M_OPERA;
            op_period = p;
        }
        else if (strcasecmp(args[1], "TWIST") == 0) {
            const char *s = args[2];
            if (strncasecmp(s, "TWIST", 5) == 0) s += 5;
            if (*s == '-') s++;
            if (strcasecmp(s, "S") == 0 || strcasecmp(s, "SHORT") == 0) tw_long = false;
            else if (strcasecmp(s, "L") == 0 || strcasecmp(s, "LONG") == 0) tw_long = true;
            else return fail("trame TWIST inconnue (%s), S ou L", args[2]);
            mode = M_TWIST;
        }
        else return fail("mode %s non disponible (CW, OPERA, TWIST)", args[1]);
        // Sans ton : CW a la frequence de la configuration, OPERA et TWIST a
        // TONE_DIGITAL_HZ (1500 Hz, milieu de la bande audio des decodeurs)
        if (argc < 4 && mode != M_CW) hz = TONE_DIGITAL_HZ;
        if (!checking) {
            keyerToneFreq((uint16_t)hz);
            keyerLedMode(mode == M_CW ? KM_CW : mode == M_OPERA ? KM_OPERA :
                         tw_long ? KM_TWIST_L : KM_TWIST_S);
        }
        return true;
    }

    if (isKeyword(cmd, "SEND")) {
        if (argc != 2) return fail("SEND : un seul texte, entre guillemets");
        char text[128];
        if (!expand(args[1], text, sizeof(text))) return false;
        if (mode == M_NONE) return fail("SEND sans MODE avant");
        if (mode == M_CW) {
            if (!text[0]) return fail("texte vide");
            if (checking) return true;
            keyerCW(text, cw_wpm);
        }
        else if (mode == M_OPERA) {
            uint32_t buf[OPERA_WORDS];
            if (!operaEncode(text, buf)) return fail("indicatif invalide pour OPERA (%s)", text);
            if (checking) return true;
            keyerWords(buf, OPERA_WORDS, op_period);
        }
        else {
            if (!tw_long && strchr(text, ' '))
                return fail("TWIST S : indicatif seul (locator : MODE TWIST L)");
            uint32_t buf[KEYER_MAX_WORDS];
            int nb = twistEncode(tw_long, text, buf, KEYER_MAX_WORDS);
            if (nb < 0) return fail(tw_long ? "indicatif ou locator invalide pour TWIST (%s)"
                                            : "indicatif invalide pour TWIST (%s)", text);
            if (checking) return true;
            keyerWords(buf, nb, 128);
        }
        snprintf(last_tx, sizeof(last_tx), "%s %.57s", mode == M_CW ? "CW" : mode == M_OPERA ? "OPERA" : "TWIST", text);
        *started = true;
        return true;
    }

    if (isKeyword(cmd, "DELAY") || isKeyword(cmd, "TUNE")) {
        bool tune = isKeyword(cmd, "TUNE");
        if (argc >= 2 && strcasecmp(args[1], "UNTIL") == 0)
            return fail("%s UNTIL demande une heure : non disponible sur TWIST-Keyer", tune ? "TUNE" : "DELAY");
        uint32_t ms;
        if (argc != 2) return fail("durée en ms attendue");
        if (!getNumber(args[1], ms)) return false;
        if (checking) return true;
        if (tune) {
            keyerTune(ms);
            strlcpy(last_tx, "TUNE", sizeof(last_tx));
        }
        else {
            keyerCwBreak();             // un espace CW apres un DELAY vaut 7 unites
            waiting = true;
            wait_end = millis() + ms;
        }
        *started = true;
        return true;
    }

    static const char *const unsupported[] = {"SET", "TIME", "ECHO", "DEBUG", "RESTART", NULL};
    for (int i = 0 ; unsupported[i] ; i++) {
        if (isKeyword(cmd, unsupported[i])) return fail("%s non disponible sur TWIST-Keyer", cmd);
    }
    return fail("commande inconnue (%s)", cmd);
}

static bool isStructure(const char *w) {
    return isKeyword(w, "LOOP") || isKeyword(w, "ENDLOOP") || isKeyword(w, "BREAK") || isKeyword(w, "IF")
        || isKeyword(w, "ELSIF") || isKeyword(w, "ELSE") || isKeyword(w, "ENDIF");
}

// --------------------------------------------------------------------------
// Verification complete (structure + chaque ligne, toutes les branches),
// sans rien emettre
// --------------------------------------------------------------------------

bool scriptCheck(const char *text, char *err, size_t errlen) {
    char buf[SCRIPT_LINE_MAX];
    char *args[ARGS_MAX];
    uint8_t types[STACK_MAX];           // pile LOOP / IF (structure seule)
    bool    has_else[STACK_MAX];
    int     depth = 0;
    bool has_tx = false;

    // La verification peut avoir lieu pendant une execution (page Script) :
    // on sauvegarde l'etat courant pour le restituer a la fin.
    uint8_t mode_save = mode;
    uint16_t wpm_save = cw_wpm, period_save = op_period;
    bool long_save = tw_long;
    int line_save = cur_line;
    char *eb_save = err_buf; size_t el_save = err_len; bool es_save = err_set;

    err_buf = err; err_len = errlen; err_set = false;
    if (err && errlen) err[0] = '\0';
    checking = true;
    check_loops = 0;
    mode = M_NONE;
    cur_line = 0;

    const char *p = text;
    while (*p && !err_set) {
        ++cur_line;
        getLine(&p, buf, sizeof(buf));
        int argc = splitArgs(buf, args);
        if (argc < 0) { fail("')' manquante"); break; }
        if (argc == 0) continue;
        const char *w = args[0];

        if (isKeyword(w, "LOOP")) {
            uint32_t n;
            if (argc > 2) fail("LOOP : un seul nombre de tours");
            else if (depth >= STACK_MAX) fail("trop de LOOP/IF imbriqués");
            else {
                // nombre de tours evalue avant d'entrer : $_LOOP y designe la boucle exterieure
                if (argc == 2 && getNumber(args[1], n) && n == 0 && !strchr(args[1], '$'))
                    fail("LOOP 0 : la boucle ne serait jamais exécutée");
                types[depth] = F_LOOP; has_else[depth] = false; depth++;
                check_loops++;
            }
        }
        else if (isKeyword(w, "ENDLOOP")) {
            if (depth == 0) fail("ENDLOOP sans LOOP");
            else if (types[depth - 1] != F_LOOP) fail("ENDIF manquant avant ENDLOOP");
            else { depth--; check_loops--; }
        }
        else if (isKeyword(w, "BREAK")) {
            if (check_loops == 0) fail("BREAK hors d'une boucle");
        }
        else if (isKeyword(w, "IF")) {
            double d;
            if (argc != 2) fail("IF : une condition (entre parenthèses si elle contient des espaces)");
            else if (depth >= STACK_MAX) fail("trop de LOOP/IF imbriqués");
            else if (evaluate(args[1], d)) { types[depth] = F_IF; has_else[depth] = false; depth++; }
        }
        else if (isKeyword(w, "ELSIF")) {
            double d;
            if (depth == 0 || types[depth - 1] != F_IF) fail("ELSIF sans IF");
            else if (has_else[depth - 1]) fail("ELSIF après ELSE");
            else if (argc != 2) fail("ELSIF : une condition");
            else evaluate(args[1], d);
        }
        else if (isKeyword(w, "ELSE")) {
            if (depth == 0 || types[depth - 1] != F_IF) fail("ELSE sans IF");
            else if (has_else[depth - 1]) fail("deux ELSE pour le même IF");
            else has_else[depth - 1] = true;
        }
        else if (isKeyword(w, "ENDIF")) {
            if (depth == 0) fail("ENDIF sans IF");
            else if (types[depth - 1] != F_IF) fail("ENDLOOP manquant avant ENDIF");
            else depth--;
        }
        else {
            bool started;
            execCommand(argc, args, &started);
            if (isKeyword(w, "SEND") || isKeyword(w, "DELAY") || isKeyword(w, "TUNE")) has_tx = true;
        }
    }
    if (!err_set && depth > 0) {
        cur_line = 0;
        fail(types[depth - 1] == F_LOOP ? "LOOP sans ENDLOOP" : "IF sans ENDIF");
    }
    if (!err_set && !has_tx) { cur_line = 0; fail("le script n'émet rien (ni SEND, ni DELAY, ni TUNE)"); }

    bool ok = !err_set;
    checking = false;
    mode = mode_save;
    cw_wpm = wpm_save;
    op_period = period_save;
    tw_long = long_save;
    cur_line = line_save;
    err_buf = eb_save; err_len = el_save; err_set = es_save;
    return ok;
}

// --------------------------------------------------------------------------
// Execution
// --------------------------------------------------------------------------

static void restartFromTop() {
    pos = script;
    line_nb = 1;
    nstack = 0;
}

static void stopWithError(const char *err) {
    keyerStop();
    running = false;
    waiting = false;
    strlcpy(status, err, sizeof(status));
    DPRINTF("Script : %s\n", err);
}

void scriptStart() {
    char err[96];
    keyerStop();
    waiting = false;
    if (!script || !scriptCheck(script, err, sizeof(err))) {
        running = false;
        strlcpy(status, script ? err : "Pas de script", sizeof(status));
        return;
    }
    mode = M_NONE;
    keyerToneFreq(0);
    keyerLedMode(KM_NONE);
    restartFromTop();
    idle_lines = 0;
    running = true;
    strlcpy(status, "En cours", sizeof(status));
}

void scriptStop() {
    keyerStop();
    keyerToneFreq(0);
    keyerLedMode(KM_NONE);
    running = false;
    waiting = false;
    strlcpy(status, "Arrêté", sizeof(status));
}

bool scriptRunning() { return running; }

// Arrete sur une erreur (et non par l'utilisateur ou faute de script lance)
bool scriptInError() {
    return !running && strncmp(status, "Arr", 3) != 0;
}

// Temps (ms) pendant lequel l'interpreteur n'a rien a faire : reste d'un
// DELAY. 0 si une ligne attend d'etre executee ou si une emission est en
// cours (le Ticker du manipulateur doit rester precis). Script arrete :
// UINT32_MAX (seuls le bouton et les LED reveillent).
uint32_t scriptIdleMs() {
    if (!running) return UINT32_MAX;
    if (keyerBusy() || !waiting) return 0;
    int32_t rem = (int32_t)(wait_end - millis());
    return (rem > 0) ? (uint32_t)rem : 0;
}
int  scriptLine()    { return running ? cur_line : 0; }
const char *scriptStatus() { return status; }
const char *scriptLastTx() { return last_tx; }

static bool topSkipped() {
    return nstack > 0 && stack[nstack - 1].skip;
}

static bool parentSkipped() {           // bloc qui contient le IF du sommet
    return nstack > 1 && stack[nstack - 2].skip;
}

static bool push(uint8_t type, bool skip) {
    if (nstack >= STACK_MAX) return fail("trop de LOOP/IF imbriqués");
    frame_t *f = &stack[nstack++];
    memset(f, 0, sizeof(*f));
    f->type = type;
    f->skip = skip;
    return true;
}

// Ligne de structure (LOOP, ENDLOOP, BREAK, IF, ELSIF, ELSE, ENDIF)
static bool execStructure(int argc, char **args) {
    const char *w = args[0];
    bool skipped = topSkipped();

    if (isKeyword(w, "LOOP")) {
        uint32_t cnt = 0;
        bool skip = skipped;
        if (!skipped && argc == 2) {
            if (!getNumber(args[1], cnt)) return false;
            if (cnt == 0) skip = true;              // LOOP 0 (calcule) : aucun tour
        }
        if (!push(F_LOOP, skip)) return false;
        frame_t *f = &stack[nstack - 1];
        f->start = pos;
        f->line = line_nb;
        f->count = cnt;
        f->nb = 1;
        return true;
    }
    if (isKeyword(w, "ENDLOOP")) {
        if (nstack == 0 || stack[nstack - 1].type != F_LOOP) return fail("ENDLOOP sans LOOP");
        frame_t *f = &stack[nstack - 1];
        if (f->skip) { nstack--; return true; }    // boucle sautee ou BREAK
        f->nb++;
        if (f->count == 0 || --f->count > 0) {
            pos = f->start;
            line_nb = f->line;
        }
        else nstack--;
        return true;
    }
    if (isKeyword(w, "BREAK")) {
        if (skipped) return true;
        for (int i = nstack - 1 ; i >= 0 ; i--) {
            stack[i].skip = true;
            if (stack[i].type == F_LOOP) return true;
        }
        return fail("BREAK hors d'une boucle");
    }
    if (isKeyword(w, "IF")) {
        if (!push(F_IF, true)) return false;
        frame_t *f = &stack[nstack - 1];
        f->ifdone = true;                           // bloc saute : aucune branche
        if (skipped) return true;
        double d;
        if (argc != 2 || !evaluate(args[1], d)) return false;
        f->skip = (d == 0);
        f->ifdone = (d != 0);
        return true;
    }
    if (isKeyword(w, "ELSIF") || isKeyword(w, "ELSE")) {
        if (nstack == 0 || stack[nstack - 1].type != F_IF) return fail("ELSE/ELSIF sans IF");
        frame_t *f = &stack[nstack - 1];
        if (parentSkipped()) return true;
        if (f->ifdone) { f->skip = true; return true; }
        if (isKeyword(w, "ELSE")) {
            f->skip = false;
            f->ifdone = true;
            return true;
        }
        double d;
        if (argc != 2 || !evaluate(args[1], d)) return false;
        f->skip = (d == 0);
        f->ifdone = (d != 0);
        return true;
    }
    // ENDIF
    if (nstack == 0 || stack[nstack - 1].type != F_IF) return fail("ENDIF sans IF");
    nstack--;
    return true;
}

void scriptLoop() {
    if (!running) return;
    if (keyerBusy()) return;
    if (waiting) {
        if ((int32_t)(millis() - wait_end) < 0) return;
        waiting = false;
    }

    char buf[SCRIPT_LINE_MAX];
    char *args[ARGS_MAX];
    char err[96];
    err_buf = err; err_len = sizeof(err); err_set = false;

    // Quelques lignes au plus par appel : loop() reste disponible
    for (int n = 0 ; n < 20 ; n++) {
        if (!*pos) restartFromTop();            // fin : on recommence
        if (++idle_lines > IDLE_MAX) {
            stopWithError("Le script tourne sans rien émettre : arrêté");
            return;
        }
        cur_line = line_nb;
        getLine(&pos, buf, sizeof(buf));
        ++line_nb;
        int argc = splitArgs(buf, args);
        if (argc < 0) { fail("')' manquante"); stopWithError(err); return; }
        if (argc == 0) continue;

        if (isStructure(args[0])) {
            if (!execStructure(argc, args)) { stopWithError(err); return; }
            continue;
        }
        if (topSkipped()) continue;

        bool started;
        if (!execCommand(argc, args, &started)) {
            stopWithError(err);
            return;
        }
        if (started) {
            idle_lines = 0;
            return;                             // attendre la fin
        }
    }
}
