/*
 * Coklu Kullanici Dosya Erisim ve Izin Kontrol Sistemi
 * Linux izin modeli (Owner / Group / Others, rwx) simulasyonu.
 *
 * Derleme : gcc -Wall -Wextra -o dosya_izin dosya_izin_sistemi.c
 * Calistir: ./dosya_izin          (etkilesimli menu)
 *           ./dosya_izin --demo   (hazir senaryolar)
 *
 * Tum denemeler erisim.log, reddedilenler ayrica basarisiz_erisimler.log
 * dosyasina yazilir. Menudeki degisiklikler sanal_disk.img dosyasinda saklanir.
 */
#include <ctype.h>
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

#define BLOK_BOYUTU    16                              /* bayt */
#define BLOK_SAYISI    128
#define DOGRUDAN_BLOK  (ICERIK_UZUNLUK / BLOK_BOYUTU)  /* inode basina blok */

#define LOG_DOSYASI           "erisim.log"
#define BASARISIZ_LOG_DOSYASI "basarisiz_erisimler.log"

#define DISK_DOSYASI "sanal_disk.img"
#define DISK_GECICI  "sanal_disk.tmp"
#define DISK_IMZA    "DIZ1"

typedef enum { OKU, YAZ, CALISTIR } Islem;

typedef struct {
    char ad[AD_UZUNLUK];
    char gruplar[MAX_GRUP][AD_UZUNLUK];
    int  grup_sayisi;
    int  root;                 /* super kullanici */
} Kullanici;

/* Dosya sisteminin genel durumu */
typedef struct {
    int blok_boyutu;
    int toplam_blok, bos_blok;
    int toplam_inode, bos_inode;
} Superblock;

/* Dosyanin meta verisi. Dosya adi burada degil, dizin girdisindedir. */
typedef struct {
    int    no;
    int    kullanimda;         /* 0 = bos inode */
    char   sahip[AD_UZUNLUK];
    char   grup[AD_UZUNLUK];
    int    izin;               /* 0..0777 sekizlik: owner|group|others */
    int    boyut;              /* bayt */
    time_t degistirme;         /* icerigin son degistigi an */
    int    blok_sayisi;
    int    bloklar[DOGRUDAN_BLOK];
} Inode;

/* Dizin girdisi: dosya adini inode numarasina baglar */
typedef struct {
    char ad[AD_UZUNLUK];
    int  inode_no;
} DizinGirdisi;

/* Bellekteki sanal disk */
static Superblock    sb = { BLOK_BOYUTU, BLOK_SAYISI, BLOK_SAYISI, MAX_DOSYA, MAX_DOSYA };
static Inode         inodelar[MAX_DOSYA];
static DizinGirdisi  dizin[MAX_DOSYA];
static char          bloklar[BLOK_SAYISI][BLOK_BOYUTU];
static unsigned char blok_dolu[BLOK_SAYISI];

static Kullanici kullanicilar[MAX_KULLANICI];
static int kullanici_sayisi = 0, dosya_sayisi = 0;
static int kalici = 0;         /* 1 ise degisiklikler diske yazilir */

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

/* Gunlugun su anki sonu; dosya yoksa 0 */
static long log_sonu(const char *dosya_adi) {
    FILE *f = fopen(dosya_adi, "r");
    if (!f) return 0;
    long n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : 0;
    fclose(f);
    return n > 0 ? n : 0;
}

/* Gunlugu verilen konumdan itibaren yazdirir (0 = tamami) */
static void log_goster(const char *dosya_adi, long baslangic) {
    FILE *f = fopen(dosya_adi, "r");
    char satir[512];
    if (!f) { printf("  (kayit yok)\n"); return; }
    fseek(f, baslangic, SEEK_SET);
    while (fgets(satir, sizeof satir, f)) printf("  %s", satir);
    fclose(f);
}

/* ------------------------------------------------------------------ */
static Kullanici *kullanici_bul(const char *ad) {
    for (int i = 0; i < kullanici_sayisi; i++)
        if (strcmp(kullanicilar[i].ad, ad) == 0) return &kullanicilar[i];
    return NULL;
}

/* Dizinde adi arar, ilgili inode'u dondurur */
static Inode *dosya_bul(const char *ad) {
    for (int i = 0; i < dosya_sayisi; i++)
        if (strcmp(dizin[i].ad, ad) == 0) return &inodelar[dizin[i].inode_no];
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Ilk bos veri blogunu ayirir; disk doluysa -1 */
static int blok_ayir(void) {
    for (int i = 0; i < BLOK_SAYISI; i++)
        if (!blok_dolu[i]) {
            blok_dolu[i] = 1;
            sb.bos_blok--;
            return i;
        }
    return -1;
}

static void blok_birak(int i) {
    memset(bloklar[i], 0, BLOK_BOYUTU);
    blok_dolu[i] = 0;
    sb.bos_blok++;
}

/* Icerigi bloklara bolerek yazar. Yer yetmezse eski icerik korunur, 0 doner. */
static int inode_yaz(Inode *ino, const char *veri) {
    size_t boyut = strlen(veri);
    if (boyut > ICERIK_UZUNLUK - 1) boyut = ICERIK_UZUNLUK - 1;
    int gereken = (int)((boyut + BLOK_BOYUTU - 1) / BLOK_BOYUTU);
    if (gereken > sb.bos_blok + ino->blok_sayisi) return 0;

    for (int i = 0; i < ino->blok_sayisi; i++) blok_birak(ino->bloklar[i]);
    for (int i = 0; i < gereken; i++) {
        size_t bas = (size_t)i * BLOK_BOYUTU;
        size_t parca = boyut - bas < BLOK_BOYUTU ? boyut - bas : BLOK_BOYUTU;
        ino->bloklar[i] = blok_ayir();
        memcpy(bloklar[ino->bloklar[i]], veri + bas, parca);
    }
    ino->blok_sayisi = gereken;
    ino->boyut = (int)boyut;
    ino->degistirme = time(NULL);
    return 1;
}

/* Inode'un bloklarini sirayla birlestirir */
static void inode_oku(const Inode *ino, char out[ICERIK_UZUNLUK]) {
    for (int i = 0; i < ino->blok_sayisi; i++) {
        int bas = i * BLOK_BOYUTU;
        int parca = ino->boyut - bas < BLOK_BOYUTU ? ino->boyut - bas : BLOK_BOYUTU;
        memcpy(out + bas, bloklar[ino->bloklar[i]], (size_t)parca);
    }
    out[ino->boyut] = '\0';
}

static void kullanici_ekle(const char *ad, int root, int n, const char *g1, const char *g2) {
    Kullanici *k = &kullanicilar[kullanici_sayisi++];
    strncpy(k->ad, ad, AD_UZUNLUK - 1);
    k->root = root;
    k->grup_sayisi = n;
    if (n > 0) strncpy(k->gruplar[0], g1, AD_UZUNLUK - 1);
    if (n > 1) strncpy(k->gruplar[1], g2, AD_UZUNLUK - 1);
}

/* Bos bir inode ve dizin girdisi ayirir; yer yoksa 0 doner */
static int dosya_ekle(const char *ad, const char *sahip, const char *grup,
                      int izin, const char *icerik) {
    int no = 0;
    while (no < MAX_DOSYA && inodelar[no].kullanimda) no++;
    if (no == MAX_DOSYA) return 0;

    Inode *ino = &inodelar[no];
    memset(ino, 0, sizeof *ino);
    ino->no = no;
    snprintf(ino->sahip, AD_UZUNLUK, "%s", sahip);
    snprintf(ino->grup, AD_UZUNLUK, "%s", grup);
    ino->izin = izin;
    ino->degistirme = time(NULL);
    if (!inode_yaz(ino, icerik)) return 0;
    ino->kullanimda = 1;

    memset(&dizin[dosya_sayisi], 0, sizeof dizin[0]);
    snprintf(dizin[dosya_sayisi].ad, AD_UZUNLUK, "%s", ad);
    dizin[dosya_sayisi].inode_no = no;
    dosya_sayisi++;
    sb.bos_inode--;
    return 1;
}

/* Harf, rakam, '.', '_' ve '-' ; en cok AD_UZUNLUK-1 karakter */
static int ad_gecerli(const char *ad) {
    size_t n = strlen(ad);
    if (n == 0 || n >= AD_UZUNLUK || strcmp(ad, ".") == 0 || strcmp(ad, "..") == 0) return 0;
    for (size_t i = 0; i < n; i++)
        if (!isalnum((unsigned char)ad[i]) && !strchr("._-", ad[i])) return 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/*
 * Kalici disk goruntusu: imza, dosya sayisi, dizin, inode tablosu, bloklar.
 * Superblock ve bos blok haritasi yuklerken inode'lardan yeniden hesaplanir.
 */
static void disk_kaydet(void) {
    if (!kalici) return;                   /* demo diske dokunmaz */
    FILE *f = fopen(DISK_GECICI, "wb");
    int ok = f != NULL;
    if (ok) {
        ok = fwrite(DISK_IMZA, 1, 4, f) == 4
          && fwrite(&dosya_sayisi, sizeof dosya_sayisi, 1, f) == 1
          && fwrite(dizin, sizeof dizin, 1, f) == 1
          && fwrite(inodelar, sizeof inodelar, 1, f) == 1
          && fwrite(bloklar, sizeof bloklar, 1, f) == 1;
        if (fclose(f) != 0) ok = 0;
    }
    if (ok) {
        remove(DISK_DOSYASI);              /* Windows'ta rename icin gerekli */
        ok = rename(DISK_GECICI, DISK_DOSYASI) == 0;
    }
    if (!ok) printf("  ! Uyari: degisiklik diske kaydedilemedi.\n");
}

/* Yuklenen verinin tutarliligini denetler, sb ve blok haritasini kurar */
static int disk_dogrula(void) {
    int inode_goruldu[MAX_DOSYA] = {0};
    if (dosya_sayisi < 0 || dosya_sayisi > MAX_DOSYA) return 0;
    memset(blok_dolu, 0, sizeof blok_dolu);
    sb.bos_blok = BLOK_SAYISI;
    sb.bos_inode = MAX_DOSYA - dosya_sayisi;

    for (int i = 0; i < dosya_sayisi; i++) {
        int no = dizin[i].inode_no;
        if (!memchr(dizin[i].ad, '\0', AD_UZUNLUK) || !ad_gecerli(dizin[i].ad)) return 0;
        if (no < 0 || no >= MAX_DOSYA || inode_goruldu[no]++) return 0;

        const Inode *ino = &inodelar[no];
        if (ino->no != no || ino->kullanimda != 1) return 0;
        if (!memchr(ino->sahip, '\0', AD_UZUNLUK) || !memchr(ino->grup, '\0', AD_UZUNLUK)) return 0;
        if (ino->izin < 0 || ino->izin > 0777) return 0;
        if (ino->boyut < 0 || ino->boyut > ICERIK_UZUNLUK - 1) return 0;
        if (ino->blok_sayisi != (ino->boyut + BLOK_BOYUTU - 1) / BLOK_BOYUTU) return 0;
        for (int j = 0; j < ino->blok_sayisi; j++) {
            int b = ino->bloklar[j];
            if (b < 0 || b >= BLOK_SAYISI || blok_dolu[b]) return 0;
            blok_dolu[b] = 1;
            sb.bos_blok--;
        }
    }
    for (int no = 0; no < MAX_DOSYA; no++)
        if (inodelar[no].kullanimda && !inode_goruldu[no]) return 0;
    return 1;
}

/* 1: yuklendi, 0: disk yok, -1: disk bozuk */
static int disk_yukle(void) {
    FILE *f = fopen(DISK_DOSYASI, "rb");
    if (!f) return 0;
    char imza[4];
    int ok = fread(imza, 1, 4, f) == 4 && memcmp(imza, DISK_IMZA, 4) == 0
          && fread(&dosya_sayisi, sizeof dosya_sayisi, 1, f) == 1
          && fread(dizin, sizeof dizin, 1, f) == 1
          && fread(inodelar, sizeof inodelar, 1, f) == 1
          && fread(bloklar, sizeof bloklar, 1, f) == 1
          && fgetc(f) == EOF;
    fclose(f);
    return ok && disk_dogrula() ? 1 : -1;
}

/* Bellekteki diski bosaltir */
static void disk_sifirla(void) {
    memset(inodelar, 0, sizeof inodelar);
    memset(dizin, 0, sizeof dizin);
    memset(bloklar, 0, sizeof bloklar);
    memset(blok_dolu, 0, sizeof blok_dolu);
    sb.bos_blok = BLOK_SAYISI;
    sb.bos_inode = MAX_DOSYA;
    dosya_sayisi = 0;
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
static int yetki_kontrol(const Kullanici *k, const Inode *d, Islem islem,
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
    Inode *d = dosya_bul(dosya_ad);

    if (!k) { logla(kul_ad, islem_adi(islem), dosya_ad, 0, "kullanici bulunamadi");
              printf("  X Kullanici bulunamadi.\n"); return 0; }
    if (!d) { logla(kul_ad, islem_adi(islem), dosya_ad, 0, "dosya bulunamadi");
              printf("  X Dosya bulunamadi.\n"); return 0; }

    int ok = yetki_kontrol(k, d, islem, aciklama, sizeof aciklama);
    logla(kul_ad, islem_adi(islem), dosya_ad, ok, aciklama);

    if (!ok) { printf("  X ERISIM REDDEDILDI: %s\n", aciklama); return 0; }

    if (islem == OKU) {
        char icerik[ICERIK_UZUNLUK];
        inode_oku(d, icerik);
        printf("  OK [%s] %s -> icerik: \"%s\"\n", kul_ad, dosya_ad, icerik);
    } else if (islem == YAZ) {
        if (yeni_icerik && !inode_yaz(d, yeni_icerik)) {
            printf("  X Diskte yeterli bos blok yok.\n");
            return 0;
        }
        disk_kaydet();
        printf("  OK [%s] %s dosyasina yazildi (%s)\n", kul_ad, dosya_ad, aciklama);
    } else
        printf("  OK [%s] %s calistirildi (simulasyon, %s)\n", kul_ad, dosya_ad, aciklama);
    return 1;
}

/* Temel dosya islemleri: hepsi erisim() icindeki yetki denetiminden gecer */
static int read_file(const char *kul_ad, const char *dosya_ad) {
    return erisim(kul_ad, dosya_ad, OKU, NULL);
}

static int write_file(const char *kul_ad, const char *dosya_ad, const char *veri) {
    return erisim(kul_ad, dosya_ad, YAZ, veri);
}

static int execute_file(const char *kul_ad, const char *dosya_ad) {
    return erisim(kul_ad, dosya_ad, CALISTIR, NULL);
}

static int islem_reddet(const char *kul_ad, const char *islem, const char *dosya_ad,
                        const char *sebep) {
    logla(kul_ad, islem, dosya_ad, 0, sebep);
    printf("  X %s\n", sebep);
    return 0;
}

/* Yeni dosya bos olusur: sahibi olusturan, grubu ilk grubu, izni 0644 */
static int create_file(const char *kul_ad, const char *dosya_ad) {
    Kullanici *k = kullanici_bul(kul_ad);
    if (!k) return islem_reddet(kul_ad, "create", dosya_ad, "kullanici bulunamadi");
    if (!ad_gecerli(dosya_ad))
        return islem_reddet(kul_ad, "create", dosya_ad, "gecersiz dosya adi");
    if (dosya_bul(dosya_ad))
        return islem_reddet(kul_ad, "create", dosya_ad, "bu adda bir dosya zaten var");
    if (!dosya_ekle(dosya_ad, k->ad, k->grup_sayisi ? k->gruplar[0] : k->ad, 0644, ""))
        return islem_reddet(kul_ad, "create", dosya_ad, "bos inode yok");

    logla(kul_ad, "create", dosya_ad, 1, "rw-r--r--");
    disk_kaydet();
    printf("  OK [%s] %s olusturuldu (rw-r--r--)\n", kul_ad, dosya_ad);
    return 1;
}

/*
 * Linux'ta silme yetkisi dizin izinlerine baglidir. Dizin izni modellenmedigi
 * icin kural: yalnizca dosyanin sahibi veya root silebilir.
 */
static int delete_file(const char *kul_ad, const char *dosya_ad) {
    Kullanici *k = kullanici_bul(kul_ad);
    Inode *d = dosya_bul(dosya_ad);
    if (!k || !d)
        return islem_reddet(kul_ad, "delete", dosya_ad, "kullanici veya dosya bulunamadi");
    if (!k->root && strcmp(k->ad, d->sahip) != 0)
        return islem_reddet(kul_ad, "delete", dosya_ad, "yalnizca sahip veya root silebilir");

    logla(kul_ad, "delete", dosya_ad, 1, "silindi");
    int i = 0;
    while (&inodelar[dizin[i].inode_no] != d) i++;
    for (int j = 0; j < d->blok_sayisi; j++) blok_birak(d->bloklar[j]);
    memset(d, 0, sizeof *d);
    memmove(&dizin[i], &dizin[i + 1], (size_t)(dosya_sayisi - i - 1) * sizeof dizin[0]);
    dosya_sayisi--;
    memset(&dizin[dosya_sayisi], 0, sizeof dizin[0]);
    sb.bos_inode++;
    disk_kaydet();
    printf("  OK [%s] %s silindi\n", kul_ad, dosya_ad);
    return 1;
}

/*
 * Yeni izinleri hesaplar. Sekizlik (754) veya sembolik (u+x,g-w,o=r) kabul eder.
 * Sembolikte kim belirtilmezse "a" sayilir. Gecersiz girdide 0 doner.
 */
static int mod_coz(const char *s, int eski, int *yeni) {
    if (*s >= '0' && *s <= '9') {
        char *son; long m = strtol(s, &son, 8);
        if (*son != '\0' || m > 0777) return 0;
        *yeni = (int)m;
        return 1;
    }
    int izin = eski;
    for (;;) {
        int kim = 0;
        for (; *s == 'u' || *s == 'g' || *s == 'o' || *s == 'a'; s++)
            kim |= *s == 'u' ? 0700 : *s == 'g' ? 0070 : *s == 'o' ? 0007 : 0777;
        if (!kim) kim = 0777;
        if (*s != '+' && *s != '-' && *s != '=') return 0;
        while (*s == '+' || *s == '-' || *s == '=') {
            char op = *s++;
            int bit = 0;
            for (; *s == 'r' || *s == 'w' || *s == 'x'; s++)
                bit |= *s == 'r' ? 0444 : *s == 'w' ? 0222 : 0111;
            if (op == '+')      izin |= kim & bit;
            else if (op == '-') izin &= ~(kim & bit);
            else                izin = (izin & ~kim) | (kim & bit);
        }
        if (*s == '\0') break;
        if (*s++ != ',') return 0;
    }
    *yeni = izin;
    return 1;
}

static void chmod_sim(const char *kul_ad, const char *dosya_ad, const char *mod_str) {
    Kullanici *k = kullanici_bul(kul_ad);
    Inode *d = dosya_bul(dosya_ad);
    if (!k || !d) {
        logla(kul_ad, "chmod", dosya_ad, 0, "kullanici veya dosya bulunamadi");
        printf("  X Kullanici veya dosya bulunamadi.\n");
        return;
    }

    if (!k->root && strcmp(k->ad, d->sahip) != 0) {
        logla(kul_ad, "chmod", dosya_ad, 0, "yalnizca sahip veya root izin degistirebilir");
        printf("  X ERISIM REDDEDILDI: yalnizca sahip veya root izin degistirebilir.\n");
        return;
    }
    int mod;
    if (!mod_coz(mod_str, d->izin, &mod)) {
        logla(kul_ad, "chmod", dosya_ad, 0, "gecersiz mod");
        printf("  X Gecersiz mod (orn. 754 veya u+x,g-w,o=r).\n");
        return;
    }
    char eski[10], yeni[10], acik[64];
    izin_metni(d->izin, eski);
    d->izin = mod;
    izin_metni(d->izin, yeni);
    snprintf(acik, sizeof acik, "%s -> %s", eski, yeni);
    logla(kul_ad, "chmod", dosya_ad, 1, acik);
    disk_kaydet();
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
    Inode *d = dosya_bul(dosya_ad);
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
    disk_kaydet();
    printf("  OK sahiplik guncellendi: %s\n", acik);
}

/* ls -li benzeri liste */
static void list_files(void) {
    printf("  %-7s%-11s%-9s%-10s%6s  %s\n", "Inode", "Izinler", "Sahip", "Grup", "Boyut", "Dosya");
    printf("  -------------------------------------------------------\n");
    for (int i = 0; i < dosya_sayisi; i++) {
        const Inode *ino = &inodelar[dizin[i].inode_no];
        char m[10]; izin_metni(ino->izin, m);
        printf("  %-7d-%-10s%-9s%-10s%6d  %s\n",
               ino->no, m, ino->sahip, ino->grup, ino->boyut, dizin[i].ad);
    }
}

static void disk_bilgisi(void) {
    printf("  Superblock: blok boyutu=%d B, blok=%d (bos %d), inode=%d (bos %d)\n",
           sb.blok_boyutu, sb.toplam_blok, sb.bos_blok, sb.toplam_inode, sb.bos_inode);
    for (int i = 0; i < dosya_sayisi; i++) {
        const Inode *ino = &inodelar[dizin[i].inode_no];
        char zaman[32];
        strftime(zaman, sizeof zaman, "%H:%M:%S", localtime(&ino->degistirme));
        printf("  inode %-2d %-12s %3d B  degisme %s  bloklar:",
               ino->no, dizin[i].ad, ino->boyut, zaman);
        for (int j = 0; j < ino->blok_sayisi; j++) printf(" %d", ino->bloklar[j]);
        printf("\n");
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
static void ornek_kullanicilar(void) {
    kullanici_ekle("ahmet",  0, 1, "yazilim", NULL);
    kullanici_ekle("ayse",   0, 2, "yazilim", "yonetim");
    kullanici_ekle("mehmet", 0, 1, "muhasebe", NULL);
    kullanici_ekle("root",   1, 1, "root", NULL);
}

static void ornek_dosyalar(void) {
    dosya_ekle("rapor.txt",   "ahmet",  "yazilim",  0640, "Aylik yazilim raporu");
    dosya_ekle("backup.sh",   "ayse",   "yonetim",  0750, "#!/bin/bash yedekleme");
    dosya_ekle("maaslar.xls", "mehmet", "muhasebe", 0600, "Gizli maas tablosu");
    dosya_ekle("duyuru.txt",  "ayse",   "yonetim",  0644, "Herkese acik duyuru");
    dosya_ekle("derle.sh",    "ahmet",  "yazilim",  0775, "#!/bin/sh gcc kod.c");
    dosya_ekle("sifreler.db", "root",   "root",     0400, "Sistem parolalari");
}

static void demo(void) {
    long log_baslangic = log_sonu(BASARISIZ_LOG_DOSYASI);  /* yalnizca bu calisma */
    printf("=== DEMO ===\n\nKullanicilar:\n");
    kullanicilari_listele();
    printf("\nDosyalar:\n");
    list_files();
    printf("\nDisk yapisi:\n");
    disk_bilgisi();
    printf("\n");

    struct { const char *k, *d; Islem i; } s[] = {
        {"ahmet","rapor.txt",OKU},       {"ahmet","rapor.txt",YAZ},
        {"ayse","rapor.txt",OKU},        {"ayse","rapor.txt",YAZ},
        {"mehmet","rapor.txt",OKU},      {"mehmet","maaslar.xls",YAZ},
        {"ahmet","maaslar.xls",OKU},     {"ahmet","backup.sh",CALISTIR},
        {"ayse","backup.sh",CALISTIR},   {"mehmet","duyuru.txt",OKU},
        {"mehmet","duyuru.txt",YAZ},     {"ahmet","derle.sh",CALISTIR},
        {"mehmet","derle.sh",CALISTIR},  {"ahmet","sifreler.db",OKU},
        {"root","sifreler.db",OKU},      {"root","sifreler.db",CALISTIR},
    };
    for (size_t i = 0; i < sizeof s / sizeof s[0]; i++) {
        printf("%-7s %-8s %-12s\n", s[i].k, islem_adi(s[i].i), s[i].d);
        erisim(s[i].k, s[i].d, s[i].i, "guncellendi");
    }
    printf("\n--- chmod denemeleri ---\n");
    chmod_sim("mehmet", "rapor.txt", "777");
    chmod_sim("ahmet",  "rapor.txt", "664");
    printf("mehmet  read     rapor.txt   (664 sonrasi)\n");
    read_file("mehmet", "rapor.txt");
    chmod_sim("ahmet",  "rapor.txt", "o-r");               /* sembolik */
    printf("mehmet  read     rapor.txt   (o-r sonrasi)\n");
    read_file("mehmet", "rapor.txt");
    chmod_sim("ahmet",  "rapor.txt", "u+z");               /* gecersiz mod */
    chmod_sim("ahmet",  "yok.txt",   "644");               /* olmayan dosya */

    printf("\n--- chown denemeleri ---\n");
    chown_sim("ahmet", "rapor.txt", "mehmet", "");          /* sahip: yalnizca root */
    chown_sim("ahmet", "rapor.txt", "", "muhasebe");        /* uyesi olmadigi grup */
    chown_sim("root",  "rapor.txt", "mehmet", "muhasebe");  /* basarili */
    printf("mehmet  write    rapor.txt   (artik sahibi)\n");
    write_file("mehmet", "rapor.txt", "mehmet guncelledi");

    printf("\n--- create / delete denemeleri ---\n");
    create_file("mehmet", "not.txt");
    write_file("mehmet", "not.txt", "toplanti notu");
    create_file("ahmet", "not.txt");                        /* ayni ad */
    delete_file("ahmet", "not.txt");                        /* sahibi degil */
    delete_file("mehmet", "not.txt");

    printf("\n--- Islemlerden sonra disk yapisi ---\n");
    disk_bilgisi();

    printf("\n--- Basarisiz erisim kayitlari (%s) ---\n", BASARISIZ_LOG_DOSYASI);
    log_goster(BASARISIZ_LOG_DOSYASI, log_baslangic);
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
    char aktif[AD_UZUNLUK], giris[ICERIK_UZUNLUK], dosya[AD_UZUNLUK];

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
               " n) Yeni dosya olustur (create)\n d) Dosya sil (delete)\n"
               " 7) Kullanicilari goster\n"
               " 8) Tum erisim kayitlari\n 9) Basarisiz erisim kayitlari\n"
               " i) Disk yapisi (superblock, inode, bloklar)\n"
               " 0) Cikis\n", aktif);
        oku_satir("Secim: ", giris, sizeof giris);

        switch (giris[0]) {
        case '0': return;
        case '1': { char y[AD_UZUNLUK];
                    oku_satir("Kullanici adi: ", y, sizeof y);
                    if (kullanici_bul(y)) strcpy(aktif, y);
                    else printf("  Kullanici bulunamadi.\n");
                    break; }
        case '2': list_files(); break;
        case '3': oku_satir("Dosya adi: ", dosya, sizeof dosya);
                  read_file(aktif, dosya); break;
        case '4': oku_satir("Dosya adi: ", dosya, sizeof dosya);
                  oku_satir("Yeni icerik: ", giris, sizeof giris);
                  write_file(aktif, dosya, giris); break;
        case '5': oku_satir("Dosya adi: ", dosya, sizeof dosya);
                  execute_file(aktif, dosya); break;
        case 'i': disk_bilgisi(); break;
        case 'n': oku_satir("Yeni dosya adi: ", giris, sizeof giris);
                  create_file(aktif, giris); break;
        case 'd': oku_satir("Silinecek dosya adi: ", dosya, sizeof dosya);
                  delete_file(aktif, dosya); break;
        case '6': oku_satir("Dosya adi: ", dosya, sizeof dosya);
                  oku_satir("Yeni mod (orn. 754 veya u+x,g-w): ", giris, sizeof giris);
                  chmod_sim(aktif, dosya, giris); break;
        case 'c': { char sahip[AD_UZUNLUK], grup[AD_UZUNLUK];
                    oku_satir("Dosya adi: ", dosya, sizeof dosya);
                    oku_satir("Yeni sahip (bos = degismez): ", sahip, sizeof sahip);
                    oku_satir("Yeni grup  (bos = degismez): ", grup, sizeof grup);
                    chown_sim(aktif, dosya, sahip, grup);
                    break; }
        case '7': kullanicilari_listele(); break;
        case '8': log_goster(LOG_DOSYASI, 0); break;
        case '9': log_goster(BASARISIZ_LOG_DOSYASI, 0); break;
        default:  printf("  Gecersiz secim.\n");
        }
    }
}

int main(int argc, char **argv) {
    ornek_kullanicilar();
    if (argc > 1 && strcmp(argv[1], "--demo") == 0) {
        ornek_dosyalar();          /* demo hep ayni veriyle baslar */
        demo();
        return 0;
    }

    int durum = disk_yukle();
    if (durum < 0) {
        remove(DISK_DOSYASI ".bozuk");
        if (rename(DISK_DOSYASI, DISK_DOSYASI ".bozuk") != 0) {
            printf("Disk goruntusu bozuk ve tasinamadi: %s\n", DISK_DOSYASI);
            return 1;
        }
        printf("Uyari: disk goruntusu bozuk, %s.bozuk olarak ayrildi.\n", DISK_DOSYASI);
    }
    if (durum != 1) {
        disk_sifirla();
        ornek_dosyalar();
    }
    kalici = 1;
    menu();
    return 0;
}
