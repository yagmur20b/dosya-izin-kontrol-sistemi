#ifndef PAROLA_H
#define PAROLA_H

/* Metnin SHA-256 ozetini 64 haneli onaltilik yazi olarak verir */
void sha256_hex(const char *metin, char out[65]);

/* "kullanici:parola" ozetini kayitli ozetle karsilastirir */
int parola_dogru(const char *kullanici, const char *parola, const char *kayitli_ozet);

#endif
