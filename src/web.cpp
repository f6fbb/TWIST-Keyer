/***************************************************************************

TWIST-Keyer - point d'acces WiFi, portail captif et pages de configuration

Le point d'acces demarre a la mise sous tension et s'arrete apres
config.ap_minutes minutes (0 = jamais). Tant qu'un client y est connecte,
le delai repart de zero : il ne coupe jamais une session en cours. Le
bouton (BOOT) l'active ou le coupe a chaque appui. WiFi coupe, l'ESP8266 consomme ~15 mA ; l'ESP32-C3
peut alors dormir (sommeil leger) pendant les DELAY.

***************************************************************************/

#include "keyer.h"
#include <DNSServer.h>
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
typedef ESP8266WebServer BaseServer;
#else
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
typedef WebServer BaseServer;
#endif

// Le serveur web de l'Arduino ne traite qu'une connexion a la fois. Les
// navigateurs (Safari, Chrome) ouvrent souvent une connexion d'avance, sans
// requete, ou gardent la precedente ouverte : le serveur attend alors jusqu'a
// 5 s (HTTP_MAX_DATA_WAIT) qu'elle envoie quelque chose, avant de passer a la
// connexion qui porte la vraie requete. On abandonne une connexion muette
// apres IDLE_DROP_MS (une vraie requete arrive en quelques millisecondes).
#define IDLE_DROP_MS 500
class QuickServer : public BaseServer {
public:
    using BaseServer::BaseServer;
    void handleClientQuick() {
        if ((_currentStatus == HC_WAIT_READ || _currentStatus == HC_WAIT_CLOSE)
            && !_currentClient.available() && (millis() - _statusChange) > IDLE_DROP_MS) {
            _currentClient.stop();
            _currentStatus = HC_NONE;
        }
        handleClient();
    }
};
static QuickServer server(80);
static DNSServer dns;

// Adresse du point d'acces. Volontairement hors des plages privees
// (192.168.x.x, 10.x.x.x) : beaucoup d'Android, dont les Samsung, ne signalent
// pas de portail captif si leur test de connexion aboutit a une adresse privee.
// Sans consequence : ce reseau n'est relie a rien d'autre. Pour revenir a
// l'ancienne adresse, changer seulement cette ligne.
#define AP_ADDR "4.3.2.1"
static IPAddress ap_ip;                 // AP_ADDR, converti dans apStart()
static bool ap_on = false;
static uint32_t ap_last = 0;            // derniere activite (client connecte, requete)

// --------------------------------------------------------------------------
// Point d'acces
// --------------------------------------------------------------------------

void apStart() {
    if (ap_on) { ap_last = millis(); return; }
    DPRINTLN("AP : demarrage");
    ap_ip.fromString(AP_ADDR);
#if defined(ESP8266)
    WiFi.forceSleepWake();
    delay(1);
#endif
    WiFi.persistent(false);             // rien en flash
    DIAG(1);
    WiFi.mode(WIFI_AP);
    DIAG(2);
#if !defined(ESP8266)
    WiFi.setTxPower(WIFI_POWER_8_5dBm); // avant le demarrage de l'AP (et redit apres)
#endif
    DIAG(3);
#if defined(ESP8266)
    WiFi.softAPConfig(ap_ip, ap_ip, IPAddress(255, 255, 255, 0));
#else
    // 5e parametre : serveur DNS annonce par le DHCP aux telephones. Sans lui,
    // le core 3.x n'active pas l'option DNS du serveur DHCP (OFFER_DNS) ;
    // certains Android (Samsung) ne detectent alors pas le portail captif.
    // 4e : debut des baux DHCP, 0 = adresse qui suit celle de l'AP.
    WiFi.softAPConfig(ap_ip, ap_ip, IPAddress(255, 255, 255, 0), IPAddress((uint32_t)0), ap_ip);
#endif
    DIAG(4);
    const char *pass = (strlen(config.ap_pass) >= 8) ? config.ap_pass : NULL;
    WiFi.softAP(config.ap_ssid, pass);
    DIAG(5);
#if !defined(ESP8266)
    // Point d'acces de configuration : quelques metres suffisent. A pleine
    // puissance (~20 dBm), l'appel de courant fait redemarrer les petites
    // cartes ESP32-C3 (detecteur de sous-tension) ; consommation reduite aussi.
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
#endif
    DIAG(6);
    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, "*", ap_ip);          // portail captif : tout nom -> l'ESP
    DIAG(7);
    server.begin();
    DIAG(8);
    ap_on = true;
    ap_last = millis();
    rgbKeyRefresh();                    // LED de manipulation : passe au blanc tout de suite
}

void apStop() {
    if (!ap_on) return;
    DPRINTLN("AP : arret");
    server.stop();
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);                // radio coupee
#if defined(ESP8266)
    WiFi.forceSleepBegin();
    delay(1);
#endif
    ap_on = false;
    rgbKeyRefresh();                    // LED de manipulation : reprend la couleur du mode
}

bool apActive() { return ap_on; }

uint32_t apRemaining() {
    if (!ap_on || config.ap_minutes == 0) return 0;
    uint32_t el = (millis() - ap_last) / 1000;
    uint32_t tot = (uint32_t)config.ap_minutes * 60;
    return (el < tot) ? tot - el : 0;
}

// --------------------------------------------------------------------------
// Aides HTML
// --------------------------------------------------------------------------

static const char HEAD[] PROGMEM = R"(<!DOCTYPE html><html><head><meta charset='utf-8'>
<meta name='viewport' content='width=device-width,initial-scale=1'><title>TWIST-Keyer</title>
<style>body{font-family:sans-serif;margin:0 auto;max-width:640px;padding:8px;background:#f4f4f4}
h1{font-size:1.3em;background:#1f4e79;color:#fff;padding:8px;margin:0 0 8px}
nav a{margin-right:12px}table{border-collapse:collapse;width:100%;table-layout:fixed}td:first-child{width:60%}td{padding:4px;border-bottom:1px solid #ddd}
input[type=text],input[type=password],input[type=number]{width:100%;box-sizing:border-box;font-size:16px}textarea{width:100%;box-sizing:border-box;font-family:monospace;font-size:16px}
button{padding:6px 14px;margin:4px 4px 4px 0}.err{color:#b00;font-weight:bold}.ok{color:#070;font-weight:bold}
pre{background:#fff;padding:6px;font-size:.85em}</style></head><body>
<h1>TWIST-Keyer</h1><nav><a href='/'>État</a><a href='/config'>Configuration</a><a href='/script'>Script</a><a href='/update'>Mise à jour</a></nav><hr>)";

// Le script retire le focus que la fenetre de connexion de l'iPhone (portail
// captif) donne au premier champ de saisie : sinon le clavier s'ouvre et la page
// est agrandie sur ce champ.
static const char FOOT[] PROGMEM = "<hr><small>TWIST-Keyer " KEYER_VERSION " (" CHIP_NAME ") - F6FBB</small>"
    "<script>addEventListener('load',function(){var e=document.activeElement;if(e&&e.blur)e.blur()})</script></body></html>";

// Pages envoyees par blocs d'environ 1,4 ko (un paquet TCP) au lieu d'un
// envoi par morceau de texte : chaque sendContent() part en plusieurs petits
// paquets, et avec l'algorithme de Nagle chacun attendait l'accuse de
// reception du precedent (jusqu'a 200 ms avec un iPhone) : 4 a 5 s par page.
static char obuf[1401];
static size_t olen = 0;

static void oflush() {
    if (!olen) return;
    obuf[olen] = '\0';
    server.sendContent(obuf);
    olen = 0;
}

static void out(const char *s) {
    while (*s) {
        if (olen >= sizeof(obuf) - 1) oflush();
        obuf[olen++] = *s++;
    }
}

static void outP(PGM_P p) {             // texte en PROGMEM (ESP8266)
    char c;
    while ((c = pgm_read_byte(p++)) != '\0') {
        if (olen >= sizeof(obuf) - 1) oflush();
        obuf[olen++] = c;
    }
}

static void pageBegin() {
    ap_last = millis();
    server.client().setNoDelay(true);   // pas d'attente de Nagle sur le dernier bloc
    olen = 0;
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "text/html; charset=utf-8", "");
    outP(HEAD);
}

static void pageEnd() {
    outP(FOOT);
    oflush();
    server.sendContent("");             // fin du transfert par blocs
}

// Texte avec les caracteres HTML proteges
static void sendEscaped(const char *s) {
    char buf[130];
    size_t n = 0;
    while (*s) {
        const char *rep = NULL;
        switch (*s) {
        case '&': rep = "&amp;"; break;
        case '<': rep = "&lt;"; break;
        case '>': rep = "&gt;"; break;
        case '"': rep = "&quot;"; break;
        case '\'': rep = "&#39;"; break;
        }
        if (rep) { while (*rep) buf[n++] = *rep++; }
        else buf[n++] = *s;
        s++;
        if (n >= sizeof(buf) - 8) { buf[n] = '\0'; out(buf); n = 0; }
    }
    buf[n] = '\0';
    if (n) out(buf);
}

static void redirect(const char *to) {
    ap_last = millis();
    server.sendHeader("Location", to);
    server.send(303, "text/plain", "");
}

// --------------------------------------------------------------------------
// Pages
// --------------------------------------------------------------------------

static const char HOME[] PROGMEM = R"(<table>
<tr><td>Script</td><td id='st'></td></tr>
<tr><td>Ligne</td><td id='ln'></td></tr>
<tr><td>Dernière émission</td><td id='tx'></td></tr>
<tr><td>Émissions</td><td id='nb'></td></tr>
<tr><td>Coupure du WiFi</td><td id='ap'></td></tr>
<tr id='vr'><td>Alimentation</td><td id='vi'></td></tr>
<tr><td>Fonctionne depuis</td><td id='up'></td></tr>
<tr><td>Mémoire libre</td><td id='hp'></td></tr>
</table>
<form method='post' action='/run'><button name='a' value='start'>Lancer</button><button name='a' value='stop'>Arrêter</button></form>
<script>
function hms(s){var h=Math.floor(s/3600),m=Math.floor(s%3600/60);return (h?h+' h ':'')+m+' min '+(s%60)+' s';}
function up(){fetch('/status').then(r=>r.json()).then(d=>{
 var st=document.getElementById('st');st.textContent=d.status;st.className=d.error?'err':(d.running?'ok':'');
 document.getElementById('ln').textContent=d.line||'-';
 document.getElementById('tx').textContent=d.last||'-';
 document.getElementById('nb').textContent=d.count;
 document.getElementById('ap').textContent=d.ap?('dans '+hms(d.ap)):'jamais (permanent)';
 if(d.vin<0)document.getElementById('vr').style.display='none';
 else document.getElementById('vi').textContent=d.vin.toFixed(1)+' V';
 document.getElementById('up').textContent=hms(d.uptime);
 document.getElementById('hp').textContent=d.heap+' octets';}).catch(()=>{});}
up();setInterval(up,2000);
</script>)";

static void handleRoot() {
    pageBegin();
    outP(HOME);
    pageEnd();
}

static void handleStatus() {
    ap_last = millis();
    char json[400];
    char st[120];
    // statut echappe pour JSON (guillemets)
    size_t n = 0;
    for (const char *p = scriptStatus() ; *p && n < sizeof(st) - 2 ; p++) {
        if (*p == '"' || *p == '\\') st[n++] = '\\';
        st[n++] = *p;
    }
    st[n] = '\0';
    char tx[80];
    n = 0;
    for (const char *p = scriptLastTx() ; *p && n < sizeof(tx) - 2 ; p++) {
        if (*p == '"' || *p == '\\') tx[n++] = '\\';
        tx[n++] = *p;
    }
    tx[n] = '\0';
    bool error = !scriptRunning() && strncmp(scriptStatus(), "Arr", 3) != 0;
    snprintf(json, sizeof(json),
             "{\"running\":%s,\"error\":%s,\"status\":\"%s\",\"line\":%d,\"last\":\"%s\",\"count\":%lu,"
             "\"ap\":%lu,\"uptime\":%lu,\"heap\":%u,\"vin\":%.2f,\"version\":\"%s\",\"build\":\"%s\"}",
             scriptRunning() ? "true" : "false", error ? "true" : "false", st, scriptLine(), tx,
             (unsigned long)keyerTxCount(), (unsigned long)apRemaining(), (unsigned long)(millis() / 1000),
             ESP.getFreeHeap(), supplyVoltage(), fw_version, fw_date);
    server.send(200, "application/json", json);
}

static void handleRun() {
    if (server.arg("a") == "start") scriptStart();
    else scriptStop();
    redirect("/");
}

// ---- Configuration ----

static void field(const char *label, const char *name, const char *value, const char *type = "text", const char *extra = "") {
    char buf[200];
    snprintf(buf, sizeof(buf), "<tr><td>%s</td><td><input type='%s' name='%s' %s value='", label, type, name, extra);
    out(buf);
    sendEscaped(value);
    out("'></td></tr>");
}

static void check(const char *label, const char *name, bool on) {
    char buf[160];
    snprintf(buf, sizeof(buf), "<tr><td>%s</td><td><input type='checkbox' name='%s'%s></td></tr>", label, name, on ? " checked" : "");
    out(buf);
}

static void configPage(const char *msg, bool error) {
    pageBegin();
    if (msg) {
        out(error ? "<p class='err'>" : "<p class='ok'>");
        sendEscaped(msg);
        out("</p>");
    }
    out("<form method='post' action='/config'><table>");
    field("Indicatif", "call", config.callsign, "text", "maxlength='11'");
    field("Locator", "loc", config.locator, "text", "maxlength='10'");
    check("Sortie inversée (active à l'état bas)", "inv", config.key_invert);
    check("Lancer le script au démarrage", "auto", config.autorun);
#if HAS_RGB
    check("LED de manipulation (suit la sortie OOK)", "led", config.led);
    check("LED RGB (flash d'état toutes les 2 s)", "rgb", config.rgb);
    check("LED RGB : suit la manipulation quand le script tourne", "rgbk", config.rgb_key);
    check("Tonalité sur GPIO5", "tone", config.tone);
#else
    check("LED (suit la manipulation, flashe à l'arrêt)", "led", config.led);
    check("Tonalité sur TXD (coupe les traces série)", "tone", config.tone);
#endif
#if HAS_SLEEP
    check("Économie d'énergie (sommeil pendant les DELAY, WiFi coupé)", "sleep", config.sleep);
#endif
    char hz[8];
    snprintf(hz, sizeof(hz), "%u", config.tone_freq);
    field("Fréquence de la tonalité CW (Hz)", "tfreq", hz, "number", "min='100' max='5000'");
    check("Sortie en PTT (active pendant toute l'émission)", "ptt", config.ptt_mode);
    char ms[8];
    snprintf(ms, sizeof(ms), "%u", config.ptt_lead);
    field("PTT : délai avant émission (ms)", "plead", ms, "number", "min='0' max='5000'");
    snprintf(ms, sizeof(ms), "%u", config.ptt_tail);
    field("PTT : maintien après émission (ms)", "ptail", ms, "number", "min='0' max='5000'");
    field("Nom du point d'accès", "ssid", config.ap_ssid, "text", "maxlength='32'");
    field("Mot de passe (vide ou 8 caractères min.)", "pass", config.ap_pass, "password", "maxlength='63'");
    char num[8];
    snprintf(num, sizeof(num), "%u", config.ap_minutes);
    field("Durée du point d'accès (min, 0 = permanent)", "apmin", num, "number", "min='0' max='1440'");
    out("</table><button>Enregistrer</button></form>"
                       "<p><small>Le nom et le mot de passe du point d'accès s'appliquent à son prochain démarrage "
                       "(bouton ou mise sous tension).<br>En mode PTT, GPIO3 commande le passage en émission "
                       "et seule la tonalité (TXD) est manipulée : cocher aussi la tonalité.</small></p>");
    pageEnd();
}

static void handleConfigGet() {
    configPage(NULL, false);
}

static void handleConfigPost() {
    String pass = server.arg("pass");
    if (pass.length() > 0 && pass.length() < 8) {
        configPage("Mot de passe trop court : 8 caractères minimum (ou vide pour un accès libre).", true);
        return;
    }
    String call = server.arg("call");
    call.trim();
    call.toUpperCase();
    String loc = server.arg("loc");
    loc.trim();
    loc.toUpperCase();
    strlcpy(config.callsign, call.c_str(), sizeof(config.callsign));
    strlcpy(config.locator, loc.c_str(), sizeof(config.locator));
    config.key_invert = server.hasArg("inv");
    config.autorun = server.hasArg("auto");
    config.led = server.hasArg("led");
#if HAS_RGB
    config.rgb = server.hasArg("rgb");
    config.rgb_key = server.hasArg("rgbk");
    if (!keyerBusy()) rgbSet(0, 0, 0);
#endif
#if HAS_SLEEP
    config.sleep = server.hasArg("sleep");
#endif
    long tf = server.arg("tfreq").toInt();
    if (tf < 100 || tf > 5000) {
        configPage("Fréquence de la tonalité : 100 à 5000 Hz.", true);
        return;
    }
    config.tone_freq = tf;
    long pl = server.arg("plead").toInt(), pt = server.arg("ptail").toInt();
    if (pl < 0 || pl > 5000 || pt < 0 || pt > 5000) {
        configPage("Délais PTT : 0 à 5000 ms.", true);
        return;
    }
    bool ptt = server.hasArg("ptt");
    bool restart = false;
    if (ptt != config.ptt_mode && scriptRunning()) {    // pas de changement de mode en pleine emission
        scriptStop();
        restart = true;
    }
    config.ptt_mode = ptt;
    config.ptt_lead = pl;
    config.ptt_tail = pt;
    config.tone = server.hasArg("tone");    // applique par toneSetup() plus bas
    if (server.arg("ssid").length()) strlcpy(config.ap_ssid, server.arg("ssid").c_str(), sizeof(config.ap_ssid));
    strlcpy(config.ap_pass, pass.c_str(), sizeof(config.ap_pass));
    long m = server.arg("apmin").toInt();
    config.ap_minutes = (m < 0) ? 0 : (m > 1440 ? 1440 : m);
    if (!keyerBusy()) keyIdle();        // polarite eventuellement changee (pas en pleine emission : PTT)
    toneSetup();
    bool ok = configWrite();
    if (restart) scriptStart();
    configPage(ok ? "Configuration enregistrée." : "Erreur d'écriture en flash.", !ok);
}

// ---- Script ----

static const char SCRIPT_HELP[] PROGMEM = R"(<pre># commentaire
MODE CW &lt;mots/min&gt; [ton]    MODE OPERA OPERA05|1|2|4|8|32|65|2H [ton]
MODE TWIST S|L [ton]          SEND "texte"  ($_CALL $_LOC $_LOC:4 $_LOOP $_SPEED $_VOLTAGE $(calcul))
                              valeur:n = n décimales, valeur,c = point remplacé par c (ex. $_VOLTAGE,V)
ton en Hz ; sans ton : CW = tonalité de la configuration, OPERA et TWIST = 1500 Hz
DELAY &lt;ms&gt;   TUNE &lt;ms&gt;      LOOP [n] ... ENDLOOP   BREAK
IF (cond) / ELSIF (cond) / ELSE / ENDIF
Expressions : $_LOOP (tour de la boucle, depuis 1), + - * / %,
 = != &lt; &lt;= &gt; &gt;=, &amp; |, RND(n) INT ROUND ABS MIN(a;b) MAX(a;b)
 DOT(v) = point CW à v mots/min (ms)   $_FRAME = durée d'une émission OPERA/TWIST du MODE (ms)
 ex. IF ($_LOOP % 3 = 0)      DELAY (1000 * $_LOOP)      DELAY (60000 - $_FRAME)
À la fin, le script recommence au début.</pre>)";

static void scriptPage(const char *text, const char *msg, bool error) {
    pageBegin();
    if (msg) {
        out(error ? "<p class='err'>" : "<p class='ok'>");
        sendEscaped(msg);
        out("</p>");
    }
    out("<form method='post' action='/script'><textarea name='s' rows='18' spellcheck='false'>");
    sendEscaped(text);
    out("</textarea><br><button name='a' value='check'>Vérifier</button>"
                       "<button name='a' value='save'>Enregistrer et lancer</button></form>");
    outP(SCRIPT_HELP);
    pageEnd();
}

static void handleScriptGet() {
    scriptPage(scriptText(), NULL, false);
}

static void handleScriptPost() {
    String text = server.arg("s");
    if (text.length() > SCRIPT_MAX) {
        scriptPage(text.c_str(), "Script trop long (4096 caractères max).", true);
        return;
    }
    char err[96];
    bool ok = scriptCheck(text.c_str(), err, sizeof(err));
    if (!ok) {
        scriptPage(text.c_str(), err, true);
        return;
    }
    if (server.arg("a") != "save") {
        scriptPage(text.c_str(), "Script correct.", false);
        return;
    }
    scriptStop();
    if (!scriptSave(text.c_str())) {
        scriptPage(text.c_str(), "Erreur d'écriture en flash.", true);
        return;
    }
    scriptStart();
    scriptPage(scriptText(), "Script enregistré et lancé.", false);
}

// ---- Mise a jour du firmware ----
//
// Seul le programme (firmware.bin) est remplace : la configuration et le
// script (LittleFS) sont conserves. Le fichier doit contenir FW_MARK, sinon
// il est refuse (un firmware ESP32, FbBeacon ou GPSDO, commence lui aussi
// par 0xE9 et passerait le controle de l'Updater). Tant que Update.end(true)
// n'est pas appele, l'ancien firmware reste en place. La signature differe
// entre l'ESP-01 et l'ESP32-C3 : chacun refuse aussi le firmware de l'autre.

#if defined(ESP8266)
static const char FW_MARK[] = "TWIST-KEYER-FIRMWARE-IMAGE";
#else
static const char FW_MARK[] = "TWIST-KEYER-C3-FIRMWARE-IMAGE";
#endif

static struct {
    bool ok;                    // ecriture en cours sans erreur
    bool found;                 // FW_MARK trouve dans le fichier
    size_t match;               // caracteres de FW_MARK deja reconnus
    bool was_running;           // script a relancer en cas d'echec
    char error[80];
} upd;

static bool restart_request = false;
static uint32_t restart_at = 0;

static const char UPDATE_PAGE[] PROGMEM = R"(<p>Envoi d'un nouveau firmware TWIST-Keyer, téléchargé au préalable depuis <b>update.f6fbb.org</b>
(la balise n'a pas d'accès à Internet).<br>
La configuration et le script sont conservés. Le script est arrêté pendant l'envoi.</p>
<form id='f'><input type='file' id='bin' accept='.bin'> <button>Envoyer</button></form>
<progress id='pr' value='0' max='100' style='width:100%;display:none'></progress>
<p id='msg'></p>
<script>
document.getElementById('f').onsubmit=function(e){
 e.preventDefault();
 var f=document.getElementById('bin').files[0];
 if(!f){return;}
 var fd=new FormData();fd.append('firmware',f,f.name);
 var x=new XMLHttpRequest(),pr=document.getElementById('pr'),m=document.getElementById('msg');
 pr.style.display='block';m.className='';m.textContent='Envoi en cours...';
 x.upload.onprogress=function(ev){if(ev.lengthComputable)pr.value=100*ev.loaded/ev.total;};
 x.onload=function(){m.className=(x.status==200)?'ok':'err';m.textContent=x.responseText;
  if(x.status==200)setTimeout(function(){location.href='/';},15000);};
 x.onerror=function(){m.className='err';m.textContent="Erreur de transfert";};
 x.open('POST','/update');x.send(fd);};
</script>)";

static void handleUpdateGet() {
    pageBegin();
    outP(UPDATE_PAGE);
    out("<!-- ");
    out(FW_MARK);        // reference : garde la signature dans le binaire
    out(" -->");
    pageEnd();
}

static void updateFail(const char *msg) {
#if defined(ESP8266)
    if (upd.ok) Update.end(false);      // abandon : rien n'est valide, ancien firmware conserve
#else
    if (upd.ok) Update.abort();
#endif
    upd.ok = false;
    if (!upd.error[0]) strlcpy(upd.error, msg, sizeof(upd.error));
}

// Avance la reconnaissance d'une signature d'un caractere ; true si complete
static bool markStep(const char *mark, size_t &match, char c) {
    if (c == mark[match]) return mark[++match] == '\0';
    match = (c == mark[0]) ? 1 : 0;
    return false;
}

static void handleUpdateUpload() {
    HTTPUpload &up = server.upload();
    ap_last = millis();
    if (up.status == UPLOAD_FILE_START) {
        memset(&upd, 0, sizeof(upd));
        upd.was_running = scriptRunning();
        scriptStop();                   // pas de manipulation retardee pendant l'ecriture
#if defined(ESP8266)
        uint32_t space = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
#else
        uint32_t space = UPDATE_SIZE_UNKNOWN;   // toute la partition OTA libre
#endif
        DPRINTF("Mise a jour : %s, place %u\n", up.filename.c_str(), space);
        upd.ok = Update.begin(space, U_FLASH);
        if (!upd.ok) strlcpy(upd.error, "Pas assez de place en flash", sizeof(upd.error));
    }
    else if (up.status == UPLOAD_FILE_WRITE) {
        if (!upd.ok) return;
        for (size_t i = 0 ; i < up.currentSize && !upd.found ; i++) {
            char c = (char) up.buf[i];
            if (markStep(FW_MARK, upd.match, c)) upd.found = true;
        }
        if (Update.write(up.buf, up.currentSize) != up.currentSize)
            updateFail("Erreur d'écriture (fichier invalide ou trop gros)");
    }
    else if (up.status == UPLOAD_FILE_END) {
        if (!upd.ok) return;
        if (!upd.found) { updateFail("Ce fichier n'est pas un firmware TWIST-Keyer : refusé"); return; }
        if (!Update.end(true)) {
            upd.ok = false;
#if defined(ESP8266)
            snprintf(upd.error, sizeof(upd.error), "Mise à jour refusée : %s", Update.getErrorString().c_str());
#else
            snprintf(upd.error, sizeof(upd.error), "Mise à jour refusée : %s", Update.errorString());
#endif
        }
    }
    else if (up.status == UPLOAD_FILE_ABORTED) {
        updateFail("Envoi interrompu");
    }
}

static void handleUpdatePost() {
    ap_last = millis();
    if (upd.ok && upd.found) {
        server.send(200, "text/plain; charset=utf-8", "Mise à jour réussie : redémarrage...");
        restart_request = true;
        restart_at = millis() + 1000;   // laisser partir la reponse
    }
    else {
        server.send(400, "text/plain; charset=utf-8", upd.error[0] ? upd.error : "Aucun fichier reçu");
        if (upd.was_running) scriptStart();
    }
}

// Portail captif : toute autre adresse renvoie sur la page d'accueil.
// Les telephones testent la connexion des leur arrivee sur l'AP (iPhone :
// captive.apple.com/hotspot-detect.html, Android : /generate_204, Windows :
// /connecttest.txt...) et n'ouvrent la fenetre du portail que si la reponse
// n'est pas celle attendue d'Internet. On repond en 302 (redirection
// classique, la mieux reconnue, l'iPhone ignorant parfois une 303 sans corps)
// avec une petite page HTML qui renvoie aussi vers l'accueil, et sans cache
// pour que le test soit refait a chaque connexion.
static void handleNotFound() {
    ap_last = millis();
    static const char page[] =
        "<!DOCTYPE html><html><head><meta http-equiv='refresh' content='0;url=http://" AP_ADDR "/'>"
        "<title>TWIST-Keyer</title></head><body><a href='http://" AP_ADDR "/'>TWIST-Keyer</a></body></html>";
    server.sendHeader("Location", "http://" AP_ADDR "/");
    server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    server.send(302, "text/html", page);
}

void webSetup() {
    server.on("/", HTTP_GET, handleRoot);
    server.on("/status", HTTP_GET, handleStatus);
    server.on("/run", HTTP_POST, handleRun);
    server.on("/config", HTTP_GET, handleConfigGet);
    server.on("/config", HTTP_POST, handleConfigPost);
    server.on("/script", HTTP_GET, handleScriptGet);
    server.on("/script", HTTP_POST, handleScriptPost);
    server.onNotFound(handleNotFound);
    server.on("/update", HTTP_GET, handleUpdateGet);
    server.on("/update", HTTP_POST, handleUpdatePost, handleUpdateUpload);
    apStart();
}

void webLoop() {
    if (restart_request && (int32_t)(millis() - restart_at) >= 0) ESP.restart();
    if (!ap_on) return;
    dns.processNextRequest();
    server.handleClientQuick();
    if (WiFi.softAPgetStationNum() > 0) ap_last = millis();    // jamais de coupure avec un client
    if (config.ap_minutes && (millis() - ap_last) > (uint32_t)config.ap_minutes * 60000UL)
        apStop();
}
