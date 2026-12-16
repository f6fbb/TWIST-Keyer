/*
The Next Generation Beacons software package include file - opera.c

Copyright
The OZ7IGY Beacon Next Generation Beacon platform implementation
Multimode.c/h, management.c/h, common.c/h, morse.c/h,
pi4.c/h, jt4.c, jt65.c/h, reedsolomon.c/h, wspr.c/h,
opera.c/h, fsk441.c/h, jt6m.c/h, iscat.c/h, jt9_t10.c/h,
msk144.c/h, ft8.c/h and qra64.c/h
Poul-Erik Hansen, OZ1CKG and Bo Hansen, OZ2M

ISCAT, FSK441, FT8, JT4, JT6M, JT65, JT9, MSK144, QRA64 and WSPR
Implementation by Joseph H. Taylor Jr., K1JT and Steven J. Franke, K9AN (FT8)

PI4
Documentation by Bo Hansen, OZ2M

JT4 and WSPR
Documentation by Andy Talbot, G4JNT

JT65
Visual C++.net by Rick Wakatori, 7L1RLL
Reed-Solomon code by Phil Karn, KA9Q

Opera
Implementation by Jose Alberto Nieto Ros, EA5HVK
Documentation by Guido ten Dolle, PE1NNZ

T10
Documentation by Joseph H. Taylor Jr., K1JT (JT9) and Igor Chernikov, UA3DJY

This file is part of Next Generation Beacons - Multimode

Multimode is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Multimode is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU General Public License for more details:
www.gnu.org/licenses
*/

// TWIST-Keyer : encodeurs OPERA (repris de FbBalise, opera.cpp) et TWIST
// (twist.cpp, inchange). Seules les fonctions d'encodage sont gardees.

#include "keyer.h"
#include "twist.h"

#define OperaMaxInfoLength          6                                                    // The maximum number of characters in info
#define OperaSymbols              239                                                    // The number of symbols in the Opera transmission

// Vitesses OPERA : nom -> duree d'un chip (ms)
static const struct { const char *name; uint16_t period; } ope_modes[] = {
    {"05", 128}, {"1", 256}, {"2", 512}, {"4", 1024}, {"8", 2048},
    {"32", 8192}, {"65", 16384}, {"2H", 32768}, {NULL, 0}
};

// "OPERA05" ou "05" -> 128 ms ; 0 si inconnu
int operaPeriod(const char *name) {
    if (strncasecmp(name, "OPERA", 5) == 0) name += 5;
    for (int i = 0 ; ope_modes[i].name ; i++) {
        if (strcasecmp(name, ope_modes[i].name) == 0) return ope_modes[i].period;
    }
    return 0;
}

static unsigned int CRC16(const unsigned long long int Value, unsigned char Length)
{
    static const unsigned int CRCTab[256] = {0x0000, 0xC0C1, 0xC181, 0x0140, 0xC301, 0x03C0, 0x0280, 0xC241, 0xC601, 0x06C0, 0x0780, 0xC741, 0x0500, 0xC5C1, 0xC481, 0x0440,
        0xCC01, 0x0CC0, 0x0D80, 0xCD41, 0x0F00, 0xCFC1, 0xCE81, 0x0E40, 0x0A00, 0xCAC1, 0xCB81, 0x0B40, 0xC901, 0x09C0, 0x0880, 0xC841,
        0xD801, 0x18C0, 0x1980, 0xD941, 0x1B00, 0xDBC1, 0xDA81, 0x1A40, 0x1E00, 0xDEC1, 0xDF81, 0x1F40, 0xDD01, 0x1DC0, 0x1C80, 0xDC41,
        0x1400, 0xD4C1, 0xD581, 0x1540, 0xD701, 0x17C0, 0x1680, 0xD641, 0xD201, 0x12C0, 0x1380, 0xD341, 0x1100, 0xD1C1, 0xD081, 0x1040,
        0xF001, 0x30C0, 0x3180, 0xF141, 0x3300, 0xF3C1, 0xF281, 0x3240, 0x3600, 0xF6C1, 0xF781, 0x3740, 0xF501, 0x35C0, 0x3480, 0xF441,
        0x3C00, 0xFCC1, 0xFD81, 0x3D40, 0xFF01, 0x3FC0, 0x3E80, 0xFE41, 0xFA01, 0x3AC0, 0x3B80, 0xFB41, 0x3900, 0xF9C1, 0xF881, 0x3840,
        0x2800, 0xE8C1, 0xE981, 0x2940, 0xEB01, 0x2BC0, 0x2A80, 0xEA41, 0xEE01, 0x2EC0, 0x2F80, 0xEF41, 0x2D00, 0xEDC1, 0xEC81, 0x2C40,
        0xE401, 0x24C0, 0x2580, 0xE541, 0x2700, 0xE7C1, 0xE681, 0x2640, 0x2200, 0xE2C1, 0xE381, 0x2340, 0xE101, 0x21C0, 0x2080, 0xE041,
        0xA001, 0x60C0, 0x6180, 0xA141, 0x6300, 0xA3C1, 0xA281, 0x6240, 0x6600, 0xA6C1, 0xA781, 0x6740, 0xA501, 0x65C0, 0x6480, 0xA441,
        0x6C00, 0xACC1, 0xAD81, 0x6D40, 0xAF01, 0x6FC0, 0x6E80, 0xAE41, 0xAA01, 0x6AC0, 0x6B80, 0xAB41, 0x6900, 0xA9C1, 0xA881, 0x6840,
        0x7800, 0xB8C1, 0xB981, 0x7940, 0xBB01, 0x7BC0, 0x7A80, 0xBA41, 0xBE01, 0x7EC0, 0x7F80, 0xBF41, 0x7D00, 0xBDC1, 0xBC81, 0x7C40,
        0xB401, 0x74C0, 0x7580, 0xB541, 0x7700, 0xB7C1, 0xB681, 0x7640, 0x7200, 0xB2C1, 0xB381, 0x7340, 0xB101, 0x71C0, 0x7080, 0xB041,
        0x5000, 0x90C1, 0x9181, 0x5140, 0x9301, 0x53C0, 0x5280, 0x9241, 0x9601, 0x56C0, 0x5780, 0x9741, 0x5500, 0x95C1, 0x9481, 0x5440,
        0x9C01, 0x5CC0, 0x5D80, 0x9D41, 0x5F00, 0x9FC1, 0x9E81, 0x5E40, 0x5A00, 0x9AC1, 0x9B81, 0x5B40, 0x9901, 0x59C0, 0x5880, 0x9841,
        0x8801, 0x48C0, 0x4980, 0x8941, 0x4B00, 0x8BC1, 0x8A81, 0x4A40, 0x4E00, 0x8EC1, 0x8F81, 0x4F40, 0x8D01, 0x4DC0, 0x4C80, 0x8C41,
        0x4400, 0x84C1, 0x8581, 0x4540, 0x8701, 0x47C0, 0x4680, 0x8641, 0x8201, 0x42C0, 0x4380, 0x8341, 0x4100, 0x81C1, 0x8081, 0x4040
    };

    unsigned long long int Val = Value;
    unsigned int CRC = 0;

    while (Length--)
    {
	    CRC = ((CRC >> 8) | ((((Val >> Length) & 1) + 48) << 8)) ^ CRCTab[CRC & 0xFF];
    }

    while (++Length < 2)
    {
	    CRC = (CRC >> 8) ^ CRCTab[CRC & 0xFF];
    }

    CRC ^= 0;

    if ((CRC & 0xFF00) == 0)
    {
	    CRC = (CRC & 0xFF) | 0x2B00;                                                     // Replace 0 in high byte with 0x2B
    }
    if ((CRC & 0x00FF) == 0)
    {
	    CRC = (CRC & 0xFF00) | 0x1B;                                                     // Replace 0 in low byte with 0x1B
    }

    return ((CRC >> 8) | ((CRC & 0xFF) << 8));                                           // Swap high and low bytes
}

static int getCharNo(char c)
{
    static const char OperaChars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

    for (int i=0 ; OperaChars[i] ; i++) {
        if (OperaChars[i] == c) {
            DPRINTF("getCharNo %c->%d\n", c, i);
            return i;
        }
    }
    DPRINTF("getCharNo %c->0\n", c);
    return 0;
}

static bool OperaMakeSymbols(const char *call, uint32_t *buf)
{
    const long long OperaVector = 0x70ABF3680C8AB;

    char Callsign[OperaMaxInfoLength];

    int I, J;

    // Align the last digit on the third position of Callsign
    int lastdigit = 0;
    for (int i = 0 ; i < (int)strlen(call) ; i++) {
        if (!isalnum(call[i]) && call[i] != ' ') return true;   // Check only alnum and space characters
        if (isdigit(call[i])) lastdigit = i;
    }

    int decalage = 2 - lastdigit;
    int lg = strlen(call);
    DPRINTLN("Callsign = {");
    for (int i = 0 ; i < 6 ; i++) {
        // idx est l'indice reellement utilise dans call[] ; c'est lui qu'il faut
        // comparer a lg, pas i (bug : quand decalage < 0, i - decalage > i, donc
        // "i > lg" laissait passer des lectures au-dela de la fin de call[]).
        int idx = i - decalage;
        Callsign[i] = (i < decalage) ? ' ' : (idx > lg) ? ' ' : call[idx];
        DPRINTLN(Callsign[i]);
    }
    DPRINTLN("}");

    if (isspace(Callsign[1]) || isalpha(Callsign[2]) || isdigit(Callsign[3]) || isdigit(Callsign[4]) || isdigit(Callsign[5]))
        return true;

    // Source encoding
    unsigned long SourceEnc;

    SourceEnc = (unsigned long) getCharNo(Callsign[0]);
    SourceEnc = SourceEnc * 36 + (unsigned long) getCharNo(Callsign[1]) - 1;
    SourceEnc = SourceEnc * 10 + (unsigned long) getCharNo(Callsign[2]) - 27;
    SourceEnc = SourceEnc * 27 + (unsigned long) getCharNo(Callsign[3]);
    SourceEnc = SourceEnc * 27 + (unsigned long) getCharNo(Callsign[4]);
    SourceEnc = SourceEnc * 27 + (unsigned long) getCharNo(Callsign[5]);

    // Serial.println(SourceEnc);

    // CRC-16
    unsigned int CRC16_First, CRC16_Second;
    unsigned long long SourceEncCRC;

    CRC16_First = CRC16(SourceEnc, 28);
    SourceEncCRC = (long long) SourceEnc;
    SourceEncCRC = (long long) (SourceEncCRC << 16) | CRC16_First;

    CRC16_Second = CRC16(SourceEncCRC, 44);
    SourceEncCRC = (SourceEncCRC << 3) | (CRC16_Second & 0x7);

    // Scrambling
    unsigned long long ScrambledBits;
    ScrambledBits = OperaVector ^ SourceEncCRC;

    // Walsh-Hadamard code
    static const unsigned char WalshHadamardTable[8] = {0x00, 0x55, 0x33, 0x66, 0x0F, 0x5A, 0x3C, 0x69};
    unsigned char WalshHadamard[17] = {0};

    for (I = 0; I < 17; I++)
    {
        J = (ScrambledBits >> (3 * I)) & 0x07;
        WalshHadamard[16 - I] = WalshHadamardTable[J];
    }

    // Interleaving
    unsigned char Interleaved[119] = {0};

    for (I = 6; I >= 0; I--)
    {
        for (J = 0; J < 17; J++)
        {
            Interleaved[(17 * (6 - I)) + J] = (WalshHadamard[J] >> I) & 1;
        }
    }

    // Manchester encoding
    unsigned char ManchesterEnc[OperaSymbols - 1] = {0};

    J = 0;
    for (I = 0; I < 119; I++)
    {
        if (Interleaved[I] == 0)
        {
            ManchesterEnc[J++] = 1;
            ManchesterEnc[J++] = 0;
        }
        else
        {
            ManchesterEnc[J++] = 0;
            ManchesterEnc[J++] = 1;
        }
    }

    int bit = 0;
    int pos = 0;

    buf[pos] = 0;
    buf[pos] |= 1; buf[pos] <<= 1;   
    buf[pos] |= 1; buf[pos] <<= 1;
    bit = 2;
    for (I = 0; I < (OperaSymbols - 2); I++)  {
        buf[pos] |= ManchesterEnc[I]; buf[pos] <<= 1; 
        if (++bit == 31) {
            bit = 0;
            buf[pos] |= 1;
            DPRINTLN(buf[pos], HEX);
            buf[++pos] = 0;
        }
    }
    // End last word
    buf[pos] |= 1;
    while (bit++ < 31) {
        buf[pos] <<= 1;
    }
    DPRINTLN(buf[7], HEX);

    DPRINTF("pos=%d\n", pos);
    
    return false;   // No error
}

bool operaEncode(const char *call, uint32_t *buf) {
    char c[OperaMaxInfoLength + 2];
    if (strlen(call) > OperaMaxInfoLength) return false;
    strlcpy(c, call, sizeof(c));
    for (char *p = c ; *p ; p++) *p = toupper((unsigned char)*p);
    return !OperaMakeSymbols(c, buf);   // OperaMakeSymbols renvoie true en cas d'erreur
}

// ----------------- TWIST -----------------------------------------------------------------
// Meme modulation qu'OPERA05 (chip de 128 ms), codage LDPC (twist.cpp).
// msg = "INDICATIF" (trame courte) ou "INDICATIF [LOCATOR]" (trame longue ;
// sans locator dans le message, celui de la configuration, 6 caracteres).
// Les chips sont ranges en mots de 32 bits : jusqu'a 31 chips par mot, le 1er
// dans le bit 31, puis la sentinelle. Renvoie le nombre de mots, -1 si erreur.

static bool twistWord(const char **msg, char *out, size_t out_size) {
    size_t n = 0;
    while (**msg && **msg != ' ') {
        if (n + 1 >= out_size) return false;
        out[n++] = *(*msg)++;
    }
    out[n] = '\0';
    while (**msg == ' ') (*msg)++;
    return true;
}

int twistEncode(bool long_frame, const char *msg, uint32_t *buf, int maxwords) {
    char call[8], loc[8];

    while (*msg == ' ') msg++;
    if (!twistWord(&msg, call, sizeof(call))) return -1;
    if (!twistWord(&msg, loc, sizeof(loc))) return -1;
    if (*msg) return -1;                        // 3e mot : refuse plutot qu'ignore

    if (!long_frame) {
        if (loc[0]) return -1;                  // locator : utiliser la trame longue
    }
    else if (!loc[0]) {
        strlcpy(loc, config.locator, 7);        // 6 caracteres
        if (strlen(loc) < 4) return -1;
    }

    uint8_t chips[TWIST_MAX_CHIPS];
    int nchips = twist_encode(call, long_frame ? loc : NULL, chips);
    DPRINTF("TWIST call=%s loc=%s chips=%d\n", call, long_frame ? loc : "-", nchips);
    if (nchips < 0) return -1;

    int words = (nchips + 30) / 31;
    if (words > maxwords) return -1;
    for (int w = 0 ; w < words ; w++) {
        int first = w * 31;
        int k = (nchips - first < 31) ? nchips - first : 31;   // chips dans ce mot
        uint32_t v = 0;
        for (int i = 0 ; i < k ; i++) {
            if (chips[first + i]) v |= 0x80000000UL >> i;
        }
        v |= 0x80000000UL >> k;                 // sentinelle juste apres le dernier chip
        buf[w] = v;
    }
    return words;
}
