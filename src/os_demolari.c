/* Sinyal, CPU zamanlama ve kilitlenme gosterimleri */
#include <stdio.h>

#include "os_demolari.h"

/* ------------------------------------------------------------------ */
/* CPU zamanlama: FCFS, zaman dilimi sinirsiz bir Round Robin'dir */
#define IS_SAYISI     4
#define ZAMAN_DILIMI  2
#define SINIRSIZ      1000
#define KUYRUK_BOYUTU 64

typedef struct { const char *ad; int gelis, sure; } Is;

/* Gelis zamanina gore sirali olmalidir */
static const Is isler[IS_SAYISI] = {
    {"ahmet", 0, 5}, {"ayse", 1, 3}, {"mehmet", 2, 8}, {"root", 3, 2},
};

static void zamanla(const char *baslik, int dilim) {
    int kalan[IS_SAYISI], ilk[IS_SAYISI], bitis[IS_SAYISI];
    int kuyruk[KUYRUK_BOYUTU], bas = 0, son = 0, gelen = 0, biten = 0, t = 0;
    for (int i = 0; i < IS_SAYISI; i++) { kalan[i] = isler[i].sure; ilk[i] = -1; bitis[i] = 0; }

    printf("--- %s ---\n  ", baslik);
    while (biten < IS_SAYISI) {
        while (gelen < IS_SAYISI && isler[gelen].gelis <= t) kuyruk[son++] = gelen++;
        if (bas == son) { t = isler[gelen].gelis; continue; }     /* CPU bos */

        int i = kuyruk[bas++];
        int calis = kalan[i] < dilim ? kalan[i] : dilim;
        if (ilk[i] < 0) ilk[i] = t;
        printf("| %s %d-%d ", isler[i].ad, t, t + calis);
        t += calis;
        kalan[i] -= calis;
        /* Bu sirada gelenler, suresi bitmeyen isten once kuyruga girer */
        while (gelen < IS_SAYISI && isler[gelen].gelis <= t) kuyruk[son++] = gelen++;
        if (kalan[i] > 0) kuyruk[son++] = i;
        else { bitis[i] = t; biten++; }
    }

    int top_yanit = 0, top_bekleme = 0, top_donus = 0;
    printf("|\n  %-8s%6s%6s%7s%7s%9s%7s\n", "Is", "Gelis", "Sure", "Bitis", "Yanit", "Bekleme", "Donus");
    for (int i = 0; i < IS_SAYISI; i++) {
        int yanit = ilk[i] - isler[i].gelis, donus = bitis[i] - isler[i].gelis;
        int bekleme = donus - isler[i].sure;
        printf("  %-8s%6d%6d%7d%7d%9d%7d\n", isler[i].ad, isler[i].gelis, isler[i].sure,
               bitis[i], yanit, bekleme, donus);
        top_yanit += yanit; top_bekleme += bekleme; top_donus += donus;
    }
    printf("  Ortalama: yanit %.2f, bekleme %.2f, donus %.2f\n\n",
           (double)top_yanit / IS_SAYISI, (double)top_bekleme / IS_SAYISI,
           (double)top_donus / IS_SAYISI);
}

int zamanlama_demo(void) {
    printf("=== CPU ZAMANLAMA ===\n\n");
    zamanla("FCFS (ilk gelen ilk calisir)", SINIRSIZ);
    zamanla("Round Robin (zaman dilimi 2)", ZAMAN_DILIMI);
    printf("Round Robin'de isler daha erken baslar, ama toplam bekleme artabilir.\n");
    return 0;
}

#ifndef _WIN32
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* Sinyaller. Isleyici yalnizca bayrak kaldirir; printf orada guvenli degildir. */
static volatile sig_atomic_t durum_istendi = 0, dur_istendi = 0;

static void sinyal_isleyici(int s) {
    if (s == SIGUSR1) durum_istendi = 1;
    else              dur_istendi = 1;
}

/* Cocuk: sinyal gelene kadar uyur. SIGTERM'de isini bitirip duzgun kapanir. */
static int yedekleme_sureci(const sigset_t *beklerken) {
    while (!dur_istendi) {
        sigsuspend(beklerken);
        if (durum_istendi) {
            durum_istendi = 0;
            printf("  [cocuk %d] SIGUSR1 alindi: calisiyorum\n", (int)getpid());
            fflush(stdout);
        }
    }
    printf("  [cocuk %d] SIGTERM alindi: duzgun kapaniyorum\n", (int)getpid());
    fflush(stdout);
    return 0;
}

static int bekle(pid_t pid, int *durum) {
    pid_t r;
    while ((r = waitpid(pid, durum, 0)) < 0 && errno == EINTR) { }
    return r == pid;
}

static pid_t cocuk_ac(const sigset_t *beklerken) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid < 0) perror("fork");
    if (pid == 0) _exit(yedekleme_sureci(beklerken));
    return pid;
}

int sinyal_demo(void) {
    struct sigaction yeni, eski_usr1, eski_term;
    sigset_t engelli, eski, beklerken;
    memset(&yeni, 0, sizeof yeni);
    yeni.sa_handler = sinyal_isleyici;
    sigemptyset(&yeni.sa_mask);
    sigemptyset(&engelli);
    sigaddset(&engelli, SIGUSR1);
    sigaddset(&engelli, SIGTERM);

    /* Sinyaller fork'tan once engellenir: cocuk hazir olmadan gelen sinyal kaybolmaz */
    sigprocmask(SIG_BLOCK, &engelli, &eski);
    sigaction(SIGUSR1, &yeni, &eski_usr1);
    sigaction(SIGTERM, &yeni, &eski_term);
    beklerken = eski;
    sigdelset(&beklerken, SIGUSR1);
    sigdelset(&beklerken, SIGTERM);

    printf("=== SINYAL DEMO ===\n\n");
    int durum = 0, ok = 0;
    pid_t pid = cocuk_ac(&beklerken);
    if (pid > 0) {
        printf("[ana %d] kill(%d, SIGUSR1): durum sor\n", (int)getpid(), (int)pid);
        fflush(stdout);
        kill(pid, SIGUSR1);
        usleep(50000);
        printf("[ana %d] kill(%d, SIGTERM): kapanmasini iste\n", (int)getpid(), (int)pid);
        fflush(stdout);
        kill(pid, SIGTERM);
        ok = bekle(pid, &durum) && WIFEXITED(durum) && WEXITSTATUS(durum) == 0;
        printf("[ana %d] cocuk %s\n\n", (int)getpid(), ok ? "normal bitti (kod 0)" : "HATA ile bitti");
    }

    pid = ok ? cocuk_ac(&beklerken) : -1;
    if (pid > 0) {
        printf("[ana %d] kill(%d, SIGKILL): yakalanamaz, hemen oldurur\n", (int)getpid(), (int)pid);
        kill(pid, SIGKILL);
        ok = bekle(pid, &durum) && WIFSIGNALED(durum) && WTERMSIG(durum) == SIGKILL;
        printf("[ana %d] cocuk %s\n", (int)getpid(), ok ? "sinyal 9 ile olduruldu" : "HATA");
    } else ok = 0;

    sigaction(SIGUSR1, &eski_usr1, NULL);
    sigaction(SIGTERM, &eski_term, NULL);
    sigprocmask(SIG_SETMASK, &eski, NULL);
    return ok ? 0 : 1;
}

/* ------------------------------------------------------------------ */
/* Kilitlenme: iki thread ayni iki kilidi ters sirada isterse birbirini bekler */
static pthread_mutex_t rapor_kilidi  = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t maaslar_kilidi = PTHREAD_MUTEX_INITIALIZER;

/* Iki thread'in ayni noktaya gelmesini bekler */
static pthread_mutex_t bulusma_kilidi = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  bulusma_kosulu = PTHREAD_COND_INITIALIZER;
static int bulusma_gelen = 0, bulusma_tur = 0;

static void bulus(void) {
    pthread_mutex_lock(&bulusma_kilidi);
    int tur = bulusma_tur;
    if (++bulusma_gelen == 2) {
        bulusma_gelen = 0;
        bulusma_tur++;
        pthread_cond_broadcast(&bulusma_kosulu);
    } else
        while (tur == bulusma_tur) pthread_cond_wait(&bulusma_kosulu, &bulusma_kilidi);
    pthread_mutex_unlock(&bulusma_kilidi);
}

typedef struct {
    const char *kul, *ad1, *ad2;
    pthread_mutex_t *kilit1, *kilit2;
    int sonuc;                 /* 1: iki kilidi de aldi */
} KilitIsi;

/* Yanlis yol. Gercekte sonsuza dek beklenirdi; demo bitsin diye sure siniri var. */
static void *ters_sirada(void *p) {
    KilitIsi *is = p;
    pthread_mutex_lock(is->kilit1);
    printf("  %-7s %s kilidini aldi, %s bekliyor\n", is->kul, is->ad1, is->ad2);
    bulus();                   /* ikisi de ilk kilidini tutuyor */
    for (int i = 0; i < 20 && !is->sonuc; i++) {
        if (pthread_mutex_trylock(is->kilit2) == 0) is->sonuc = 1;
        else usleep(10000);
    }
    bulus();                   /* ikisi de denemeyi bitirene dek kilit birakilmaz */
    if (is->sonuc) pthread_mutex_unlock(is->kilit2);
    else printf("  %-7s %s kilidini alamadi: KILITLENME\n", is->kul, is->ad2);
    pthread_mutex_unlock(is->kilit1);
    return NULL;
}

/* Dogru yol: herkes kilitleri ayni sirada alir, dongusel bekleme olusamaz */
static void *ayni_sirada(void *p) {
    KilitIsi *is = p;
    pthread_mutex_lock(is->kilit1);
    usleep(10000);
    pthread_mutex_lock(is->kilit2);
    is->sonuc = 1;
    printf("  %-7s iki kilidi de aldi, isini bitirdi\n", is->kul);
    pthread_mutex_unlock(is->kilit2);
    pthread_mutex_unlock(is->kilit1);
    return NULL;
}

static int iki_thread(void *(*islev)(void *), KilitIsi is[2]) {
    pthread_t t[2];
    if (pthread_create(&t[0], NULL, islev, &is[0]) != 0) return 0;
    if (pthread_create(&t[1], NULL, islev, &is[1]) != 0) {
        fprintf(stderr, "thread olusturulamadi\n");
        _exit(1);              /* ilk thread bulusmada bekler, join edilemez */
    }
    pthread_join(t[0], NULL);
    pthread_join(t[1], NULL);
    return 1;
}

int kilitlenme_demo(void) {
    KilitIsi ters[2] = {
        {"ahmet",  "rapor.txt",   "maaslar.xls", &rapor_kilidi,   &maaslar_kilidi, 0},
        {"mehmet", "maaslar.xls", "rapor.txt",   &maaslar_kilidi, &rapor_kilidi,   0},
    };
    KilitIsi ayni[2] = {
        {"ahmet",  "rapor.txt", "maaslar.xls", &rapor_kilidi, &maaslar_kilidi, 0},
        {"mehmet", "rapor.txt", "maaslar.xls", &rapor_kilidi, &maaslar_kilidi, 0},
    };
    printf("=== KILITLENME DEMO ===\n\n1) Kilitler ters sirada istenirse:\n");
    if (!iki_thread(ters_sirada, ters)) return 1;
    printf("\n2) Cozum, kilitleri herkes ayni sirada alir (once rapor.txt):\n");
    if (!iki_thread(ayni_sirada, ayni)) return 1;

    int ok = !ters[0].sonuc && !ters[1].sonuc && ayni[0].sonuc && ayni[1].sonuc;
    printf("\nSonuc: %s\n", ok ? "kilitlenme gosterildi ve sirali kilitle onlendi" : "HATA");
    return ok ? 0 : 1;
}

#else
static int desteklenmiyor(void) {
    printf("Bu mod Linux veya macOS gerektirir (Windows'ta WSL kullanin).\n");
    return 1;
}
int sinyal_demo(void)     { return desteklenmiyor(); }
int kilitlenme_demo(void) { return desteklenmiyor(); }
#endif
