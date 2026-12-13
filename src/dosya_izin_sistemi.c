/*
 * Coklu Kullanici Dosya Erisim ve Izin Kontrol Sistemi
 * Linux izin modeli (Owner / Group / Others, rwx) simulasyonu.
 *
 * Derleme : gcc -Wall -Wextra -o dosya_izin dosya_izin_sistemi.c
 * Calistir: ./dosya_izin          (etkilesimli menu)
 *           ./dosya_izin --demo   (hazir senaryolar)
 *
 * Tum denemeler erisim.log, reddedilenler ayrica basarisiz_erisimler.log
 * dosyasina yazilir.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define R 4
#define W 2
#define X 1

#define MAX_KULLANICI 10
#define MAX_DOSYA     20
#define MAX_GRUP      4
#define AD_UZUNLUK    32
#define ICERIK_UZUNLUK 256

#define LOG_DOSYASI           "erisim.log"
#define BASARISIZ_LOG_DOSYASI "basarisiz_erisimler.log"

typedef enum { OKU, YAZ, CALISTIR } Islem;

typedef struct {
    char ad[AD_UZUNLUK];
    char gruplar[MAX_GRUP][AD_UZUNLUK];
    int  grup_sayisi;
    int  root;                 /* super kullanici */
} Kullanici;

typedef struct {
    char ad[AD_UZUNLUK];
    char sahip[AD_UZUNLUK];
    char grup[AD_UZUNLUK];
    int  izin;                 /* 0..0777 sekizlik: owner|group|others */
    char icerik[ICERIK_UZUNLUK];
} Dosya;

static Kullanici kullanicilar[MAX_KULLANICI];
static Dosya     dosyalar[MAX_DOSYA];
static int kullanici_sayisi = 0, dosya_sayisi = 0;

/* ------------------------------------------------------------------ */
static const char *islem_adi(Islem i) {
    return i == OKU ? "read" : i == YAZ ? "write" : "execute";
}

static void zaman_yaz(char *tampon, size_t n) {
    time_t t = time(NULL);
    strftime(tampon, n, "%Y-%m-%d %H:%M:%S", localtime(&t));
}

/* Her denemeyi gunluge yazar; basarisizsa ikinci dosyaya da yazar. */
static void logla(const char *kul, const char *islem, const char *dosya,
                  int basarili, const char *aciklama) {
    char zaman[32], satir[512];
    zaman_yaz(zaman, sizeof zaman);
    snprintf(satir, sizeof satir, "[%s] %-10s kullanici=%-7s islem=%-8s dosya=%-12s %s\n",
             zaman, basarili ? "BASARILI" : "REDDEDILDI", kul, islem, dosya, aciklama);

    FILE *f = fopen(LOG_DOSYASI, "a");
    if (f) { fputs(satir, f); fclose(f); }
    if (!basarili) {
        f = fopen(BASARISIZ_LOG_DOSYASI, "a");
        if (f) { fputs(satir, f); fclose(f); }
    }
}

static void log_goster(const char *dosya_adi) {
    FILE *f = fopen(dosya_adi, "r");
    char satir[512];
    if (!f) { printf("  (kayit yok)\n"); return; }
    while (fgets(satir, sizeof satir, f)) printf("  %s", satir);
    fclose(f);
}

/* ------------------------------------------------------------------ */
static Kullanici *kullanici_bul(const char *ad) {
    for (int i = 0; i < kullanici_sayisi; i++)
        if (strcmp(kullanicilar[i].ad, ad) == 0) return &kullanicilar[i];
    return NULL;
}

static Dosya *dosya_bul(const char *ad) {
    for (int i = 0; i < dosya_sayisi; i++)
        if (strcmp(dosyalar[i].ad, ad) == 0) return &dosyalar[i];
    return NULL;
}

static void kullanici_ekle(const char *ad, int root, int n, const char *g1, const char *g2) {
    Kullanici *k = &kullanicilar[kullanici_sayisi++];
    strncpy(k->ad, ad, AD_UZUNLUK - 1);
    k->root = root;
    k->grup_sayisi = n;
    if (n > 0) strncpy(k->gruplar[0], g1, AD_UZUNLUK - 1);
    if (n > 1) strncpy(k->gruplar[1], g2, AD_UZUNLUK - 1);
}

static void dosya_ekle(const char *ad, const char *sahip, const char *grup,
                       int izin, const char *icerik) {
    Dosya *d = &dosyalar[dosya_sayisi++];
    strncpy(d->ad, ad, AD_UZUNLUK - 1);
    strncpy(d->sahip, sahip, AD_UZUNLUK - 1);
    strncpy(d->grup, grup, AD_UZUNLUK - 1);
    d->izin = izin;
    strncpy(d->icerik, icerik, ICERIK_UZUNLUK - 1);
}

static int grupta_mi(const Kullanici *k, const char *grup) {
    for (int i = 0; i < k->grup_sayisi; i++)
        if (strcmp(k->gruplar[i], grup) == 0) return 1;
    return 0;
}

/* 0754 -> "rwxr-xr--" */
static void izin_metni(int izin, char out[10]) {
    for (int i = 0; i < 3; i++) {
        int b = (izin >> (6 - 3 * i)) & 7;
        out[i * 3]     = (b & R) ? 'r' : '-';
        out[i * 3 + 1] = (b & W) ? 'w' : '-';
        out[i * 3 + 2] = (b & X) ? 'x' : '-';
    }
    out[9] = '\0';
}

/* ------------------------------------------------------------------ */
/* Yetki denetimi: Owner -> Group -> Others (ilk eslesen kategori gecerli) */
static int yetki_kontrol(const Kullanici *k, const Dosya *d, Islem islem,
                         char *aciklama, size_t n) {
    int bit = (islem == OKU) ? R : (islem == YAZ) ? W : X;

    if (k->root) {
        if (islem != CALISTIR) {
            snprintf(aciklama, n, "super kullanici (root) yetkisi");
            return 1;
        }
        if (d->izin & 0111) {
            snprintf(aciklama, n, "root, dosyada x biti var");
            return 1;
        }
        snprintf(aciklama, n, "hicbir kategoride calistirma (x) biti yok");
        return 0;
    }

    const char *kategori; int kaydirma;
    if (strcmp(k->ad, d->sahip) == 0)  { kategori = "Owner";  kaydirma = 6; }
    else if (grupta_mi(k, d->grup))    { kategori = "Group";  kaydirma = 3; }
    else                               { kategori = "Others"; kaydirma = 0; }

    if (((d->izin >> kaydirma) & 7) & bit) {
        snprintf(aciklama, n, "%s izni ile", kategori);
        return 1;
    }
    snprintf(aciklama, n, "%s kategorisinde %s izni yok", kategori, islem_adi(islem));
    return 0;
}

static int erisim(const char *kul_ad, const char *dosya_ad, Islem islem,
                  const char *yeni_icerik) {
    char aciklama[160];
    Kullanici *k = kullanici_bul(kul_ad);
    Dosya *d = dosya_bul(dosya_ad);

    if (!k) { logla(kul_ad, islem_adi(islem), dosya_ad, 0, "kullanici bulunamadi");
              printf("  X Kullanici bulunamadi.\n"); return 0; }
    if (!d) { logla(kul_ad, islem_adi(islem), dosya_ad, 0, "dosya bulunamadi");
              printf("  X Dosya bulunamadi.\n"); return 0; }

    int ok = yetki_kontrol(k, d, islem, aciklama, sizeof aciklama);
    logla(kul_ad, islem_adi(islem), dosya_ad, ok, aciklama);

    if (!ok) { printf("  X ERISIM REDDEDILDI: %s\n", aciklama); return 0; }

    if (islem == OKU)
        printf("  OK [%s] %s -> icerik: \"%s\"\n", kul_ad, d->ad, d->icerik);
    else if (islem == YAZ) {
        if (yeni_icerik) { strncpy(d->icerik, yeni_icerik, ICERIK_UZUNLUK - 1);
                           d->icerik[ICERIK_UZUNLUK - 1] = '\0'; }
        printf("  OK [%s] %s dosyasina yazildi (%s)\n", kul_ad, d->ad, aciklama);
    } else
        printf("  OK [%s] %s calistirildi (simulasyon, %s)\n", kul_ad, d->ad, aciklama);
    return 1;
}

static void chmod_sim(const char *kul_ad, const char *dosya_ad, const char *mod_str) {
    Kullanici *k = kullanici_bul(kul_ad);
    Dosya *d = dosya_bul(dosya_ad);
    if (!k || !d) { printf("  X Kullanici veya dosya bulunamadi.\n"); return; }

    if (!k->root && strcmp(k->ad, d->sahip) != 0) {
        logla(kul_ad, "chmod", dosya_ad, 0, "yalnizca sahip veya root izin degistirebilir");
        printf("  X ERISIM REDDEDILDI: yalnizca sahip veya root izin degistirebilir.\n");
        return;
    }
    char *son; long mod = strtol(mod_str, &son, 8);
    if (*mod_str == '\0' || *son != '\0' || mod < 0 || mod > 0777) {
        printf("  X Gecersiz mod (000-777 arasi sekizlik girin, orn. 754).\n");
        return;
    }
    char eski[10], yeni[10], acik[64];
    izin_metni(d->izin, eski);
    d->izin = (int)mod;
    izin_metni(d->izin, yeni);
    snprintf(acik, sizeof acik, "%s -> %s", eski, yeni);
    logla(kul_ad, "chmod", dosya_ad, 1, acik);
    printf("  OK izinler guncellendi: %s\n", acik);
}

/* En az bir kullanicinin uyesi oldugu gruplar gecerli sayilir */
static int grup_var_mi(const char *grup) {
    for (int i = 0; i < kullanici_sayisi; i++)
        if (grupta_mi(&kullanicilar[i], grup)) return 1;
    return 0;
}

/*
 * Linux kurali: sahibi yalnizca root degistirir; dosya sahibi ise grubu
 * yalnizca uyesi oldugu bir gruba cevirebilir. Bos alan degismez.
 */
static void chown_sim(const char *kul_ad, const char *dosya_ad,
                      const char *yeni_sahip, const char *yeni_grup) {
    Kullanici *k = kullanici_bul(kul_ad);
    Dosya *d = dosya_bul(dosya_ad);
    if (!k || !d) {
        logla(kul_ad, "chown", dosya_ad, 0, "kullanici veya dosya bulunamadi");
        printf("  X Kullanici veya dosya bulunamadi.\n");
        return;
    }

    int sahip_degisiyor = *yeni_sahip && strcmp(yeni_sahip, d->sahip) != 0;
    int grup_degisiyor  = *yeni_grup  && strcmp(yeni_grup,  d->grup)  != 0;

    if (!k->root &&
        (strcmp(k->ad, d->sahip) != 0 || sahip_degisiyor ||
         (grup_degisiyor && !grupta_mi(k, yeni_grup)))) {
        logla(kul_ad, "chown", dosya_ad, 0, "sahip/grup degistirme yetkisi yok");
        printf("  X ERISIM REDDEDILDI: sahip/grup degistirme yetkisi yok.\n");
        return;
    }
    if (sahip_degisiyor && !kullanici_bul(yeni_sahip)) {
        logla(kul_ad, "chown", dosya_ad, 0, "yeni sahip bulunamadi");
        printf("  X Boyle bir kullanici yok.\n");
        return;
    }
    if (grup_degisiyor && !grup_var_mi(yeni_grup)) {
        logla(kul_ad, "chown", dosya_ad, 0, "yeni grup bulunamadi");
        printf("  X Boyle bir grup yok.\n");
        return;
    }
    if (!sahip_degisiyor && !grup_degisiyor) {
        printf("  Degisiklik yok.\n");
        return;
    }

    char eski[2 * AD_UZUNLUK], acik[160];
    snprintf(eski, sizeof eski, "%s:%s", d->sahip, d->grup);
    if (sahip_degisiyor) snprintf(d->sahip, AD_UZUNLUK, "%s", yeni_sahip);
    if (grup_degisiyor)  snprintf(d->grup,  AD_UZUNLUK, "%s", yeni_grup);
    snprintf(acik, sizeof acik, "%s -> %s:%s", eski, d->sahip, d->grup);
    logla(kul_ad, "chown", dosya_ad, 1, acik);
    printf("  OK sahiplik guncellendi: %s\n", acik);
}

static void dosyalari_listele(void) {
    printf("  %-11s%-9s%-10s%s\n", "Izinler", "Sahip", "Grup", "Dosya");
    printf("  --------------------------------------------\n");
    for (int i = 0; i < dosya_sayisi; i++) {
        char m[10]; izin_metni(dosyalar[i].izin, m);
        printf("  -%-10s%-9s%-10s%s\n", m, dosyalar[i].sahip, dosyalar[i].grup, dosyalar[i].ad);
    }
}

static void kullanicilari_listele(void) {
    for (int i = 0; i < kullanici_sayisi; i++) {
        printf("  %-8s gruplar:", kullanicilar[i].ad);
        for (int j = 0; j < kullanicilar[i].grup_sayisi; j++)
            printf(" %s", kullanicilar[i].gruplar[j]);
        printf("%s\n", kullanicilar[i].root ? "  [root]" : "");
    }
}

/* ------------------------------------------------------------------ */
static void ornek_veri(void) {
    kullanici_ekle("ahmet",  0, 1, "yazilim", NULL);
    kullanici_ekle("ayse",   0, 2, "yazilim", "yonetim");
    kullanici_ekle("mehmet", 0, 1, "muhasebe", NULL);
    kullanici_ekle("root",   1, 1, "root", NULL);

    dosya_ekle("rapor.txt",   "ahmet",  "yazilim",  0640, "Aylik yazilim raporu");
    dosya_ekle("backup.sh",   "ayse",   "yonetim",  0750, "#!/bin/bash yedekleme");
    dosya_ekle("maaslar.xls", "mehmet", "muhasebe", 0600, "Gizli maas tablosu");
    dosya_ekle("duyuru.txt",  "ayse",   "yonetim",  0644, "Herkese acik duyuru");
    dosya_ekle("kod.c",       "ahmet",  "yazilim",  0775, "int main(){return 0;}");
    dosya_ekle("sifreler.db", "root",   "root",     0400, "Sistem parolalari");
}

static void demo(void) {
    printf("=== DEMO ===\n\nKullanicilar:\n");
    kullanicilari_listele();
    printf("\nDosyalar:\n");
    dosyalari_listele();
    printf("\n");

    struct { const char *k, *d; Islem i; } s[] = {
        {"ahmet","rapor.txt",OKU},       {"ahmet","rapor.txt",YAZ},
        {"ayse","rapor.txt",OKU},        {"ayse","rapor.txt",YAZ},
        {"mehmet","rapor.txt",OKU},      {"mehmet","maaslar.xls",YAZ},
        {"ahmet","maaslar.xls",OKU},     {"ahmet","backup.sh",CALISTIR},
        {"ayse","backup.sh",CALISTIR},   {"mehmet","duyuru.txt",OKU},
        {"mehmet","duyuru.txt",YAZ},     {"ahmet","kod.c",CALISTIR},
        {"mehmet","kod.c",CALISTIR},     {"ahmet","sifreler.db",OKU},
        {"root","sifreler.db",OKU},      {"root","sifreler.db",CALISTIR},
    };
    for (size_t i = 0; i < sizeof s / sizeof s[0]; i++) {
        printf("%-7s %-8s %-12s\n", s[i].k, islem_adi(s[i].i), s[i].d);
        erisim(s[i].k, s[i].d, s[i].i, "guncellendi");
    }
    printf("\n--- chmod denemeleri ---\n");
    chmod_sim("mehmet", "rapor.txt", "777");
    chmod_sim("ahmet",  "rapor.txt", "664");

    printf("\n--- chown denemeleri ---\n");
    chown_sim("ahmet", "rapor.txt", "mehmet", "");          /* sahip: yalnizca root */
    chown_sim("ahmet", "rapor.txt", "", "muhasebe");        /* uyesi olmadigi grup */
    chown_sim("root",  "rapor.txt", "mehmet", "muhasebe");  /* basarili */
    printf("mehmet  write    rapor.txt   (artik sahibi)\n");
    erisim("mehmet", "rapor.txt", YAZ, "mehmet guncelledi");

    printf("\n--- Basarisiz erisim kayitlari (%s) ---\n", BASARISIZ_LOG_DOSYASI);
    log_goster(BASARISIZ_LOG_DOSYASI);
}

/* ------------------------------------------------------------------ */
static void oku_satir(const char *istem, char *out, size_t n) {
    printf("%s", istem);
    if (!fgets(out, (int)n, stdin)) { printf("\n"); exit(0); }  /* girdi bitti (EOF) */
    if (!strchr(out, '\n')) {   /* uzun satirin kalani sonraki soruya gitmesin */
        int c;
        while ((c = getchar()) != '\n' && c != EOF) { }
    }
    out[strcspn(out, "\n")] = '\0';
}

static void menu(void) {
    char aktif[AD_UZUNLUK], giris[ICERIK_UZUNLUK], dosya[AD_UZUNLUK], mod[16];

    kullanicilari_listele();
    do {
        oku_satir("Giris yapilacak kullanici: ", aktif, sizeof aktif);
        if (!kullanici_bul(aktif)) printf("  Boyle bir kullanici yok.\n");
    } while (!kullanici_bul(aktif));

    for (;;) {
        printf("\n==== DOSYA IZIN KONTROL SISTEMI ====\n"
               " Aktif kullanici: %s\n"
               " 1) Kullanici degistir\n 2) Dosyalari listele (ls -l)\n"
               " 3) Dosya oku\n 4) Dosyaya yaz\n 5) Dosya calistir\n"
               " 6) Izin degistir (chmod)\n c) Sahip/grup degistir (chown)\n"
               " 7) Kullanicilari goster\n"
               " 8) Tum erisim kayitlari\n 9) Basarisiz erisim kayitlari\n"
               " 0) Cikis\n", aktif);
        oku_satir("Secim: ", giris, sizeof giris);

        switch (giris[0]) {
        case '0': return;
        case '1': { char y[AD_UZUNLUK];
                    oku_satir("Kullanici adi: ", y, sizeof y);
                    if (kullanici_bul(y)) strcpy(aktif, y);
                    else printf("  Kullanici bulunamadi.\n");
                    break; }
        case '2': dosyalari_listele(); break;
        case '3': oku_satir("Dosya adi: ", dosya, sizeof dosya);
                  erisim(aktif, dosya, OKU, NULL); break;
        case '4': oku_satir("Dosya adi: ", dosya, sizeof dosya);
                  oku_satir("Yeni icerik: ", giris, sizeof giris);
                  erisim(aktif, dosya, YAZ, giris); break;
        case '5': oku_satir("Dosya adi: ", dosya, sizeof dosya);
                  erisim(aktif, dosya, CALISTIR, NULL); break;
        case '6': oku_satir("Dosya adi: ", dosya, sizeof dosya);
                  oku_satir("Yeni mod (orn. 754): ", mod, sizeof mod);
                  chmod_sim(aktif, dosya, mod); break;
        case 'c': { char sahip[AD_UZUNLUK], grup[AD_UZUNLUK];
                    oku_satir("Dosya adi: ", dosya, sizeof dosya);
                    oku_satir("Yeni sahip (bos = degismez): ", sahip, sizeof sahip);
                    oku_satir("Yeni grup  (bos = degismez): ", grup, sizeof grup);
                    chown_sim(aktif, dosya, sahip, grup);
                    break; }
        case '7': kullanicilari_listele(); break;
        case '8': log_goster(LOG_DOSYASI); break;
        case '9': log_goster(BASARISIZ_LOG_DOSYASI); break;
        default:  printf("  Gecersiz secim.\n");
        }
    }
}

int main(int argc, char **argv) {
    ornek_veri();
    if (argc > 1 && strcmp(argv[1], "--demo") == 0) demo();
    else menu();
    return 0;
}
