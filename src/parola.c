/*
 * Parola denetimi. Parola duz metin saklanmaz, SHA-256 ozeti saklanir.
 * Kullanici adi ozete katilir; ayni parolayi secen iki kisinin ozeti farkli olur.
 * Not: gercek sistemler bilerek yavas ozetler (yescrypt, bcrypt) kullanir.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "parola.h"

static const uint32_t K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static uint32_t dondur(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void blok_isle(uint32_t h[8], const unsigned char *p) {
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 |
               (uint32_t)p[4*i+2] << 8 | p[4*i+3];
    for (int i = 16; i < 64; i++) {
        uint32_t a = w[i-15], b = w[i-2];
        w[i] = w[i-16] + (dondur(a, 7) ^ dondur(a, 18) ^ (a >> 3))
             + w[i-7]  + (dondur(b, 17) ^ dondur(b, 19) ^ (b >> 10));
    }
    memcpy(s, h, sizeof s);
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = s[7] + (dondur(s[4], 6) ^ dondur(s[4], 11) ^ dondur(s[4], 25))
                    + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
        uint32_t t2 = (dondur(s[0], 2) ^ dondur(s[0], 13) ^ dondur(s[0], 22))
                    + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 7 * sizeof s[0]);
        s[4] += t1;
        s[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += s[i];
}

void sha256_hex(const char *metin, char out[65]) {
    uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                      0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    size_t n = strlen(metin), toplam = ((n + 8) / 64 + 1) * 64;
    uint64_t bit = (uint64_t)n * 8;

    for (size_t bas = 0; bas < toplam; bas += 64) {
        unsigned char blok[64];
        for (size_t i = 0; i < 64; i++) {
            size_t k = bas + i;
            blok[i] = k < n ? (unsigned char)metin[k]
                    : k == n ? 0x80                                       /* dolgu baslangici */
                    : k >= toplam - 8 ? (unsigned char)(bit >> (8 * (toplam - 1 - k)))
                    : 0;
        }
        blok_isle(h, blok);
    }
    for (int i = 0; i < 8; i++) snprintf(out + 8 * i, 9, "%08x", (unsigned)h[i]);
}

int parola_dogru(const char *kullanici, const char *parola, const char *kayitli_ozet) {
    char metin[320], ozet[65];
    int n = snprintf(metin, sizeof metin, "%s:%s", kullanici, parola);
    if (n < 0 || (size_t)n >= sizeof metin) return 0;
    sha256_hex(metin, ozet);
    return strcmp(ozet, kayitli_ozet) == 0;
}
