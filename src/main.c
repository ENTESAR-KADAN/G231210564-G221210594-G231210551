#include "../common/utils.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

// Ctrl+C geldiginde programin temiz kapanip metrikleri yazmasi icin bayrak
static volatile sig_atomic_t g_durdur = 0;

static void sinyal_yakala(int sig) {
    (void)sig;
    g_durdur = 1;
}

// Yuklenen yapilandirmayi baslangicta ozet olarak gosterir
static void config_ozeti_yazdir(const Sistem *sis) {
    int i;
    printf("\n--- Yapilandirma Ozeti ---\n");
    printf("Calisma suresi: %d saniye\n", sis->calisma_suresi_sn);
    printf("Tamponlar (%d): ", sis->tampon_sayisi);
    for (i = 0; i < sis->tampon_sayisi; i++) {
        printf("%s[%d] ", sis->tamponlar[i].ad, sis->tamponlar[i].kapasite);
    }
    printf("\nIs parcaciklari (%d):\n", sis->thread_sayisi);
    for (i = 0; i < sis->thread_sayisi; i++) {
        const IsParcacigi *th = &sis->threadler[i];
        if (th->tur == TUR_URETICI) {
            if (th->cift_kilit) {
                printf("  [Uretici-CiftKilit] %s -> %s & %s (her %d ms)\n",
                       th->ad,
                       sis->tamponlar[th->cikti_idx].ad,
                       sis->tamponlar[th->ikinci_cikti_idx].ad,
                       th->aralik_ms);
            } else {
                printf("  [Uretici]           %s -> %s (her %d ms)\n",
                       th->ad, sis->tamponlar[th->cikti_idx].ad, th->aralik_ms);
            }
        } else if (th->tur == TUR_TUKETICI) {
            printf("  [Tuketici]          %s -> %s (her %d ms)\n",
                   sis->tamponlar[th->girdi_idx].ad, th->ad, th->aralik_ms);
        } else {
            printf("  [Donusturucu]       %s -> %s -> %s (her %d ms)\n",
                   sis->tamponlar[th->girdi_idx].ad,
                   th->ad,
                   sis->tamponlar[th->cikti_idx].ad,
                   th->aralik_ms);
        }
    }
    printf("--------------------------\n\n");
}

// Sistemi ve config dosyasini hazirlar
static bool simulasyon_hazirla(Sistem *sis, const char *config_dosyasi) {
    sistem_baslat(sis);
    if (config_yukle(sis, config_dosyasi) != 0) {
        sistem_temizle(sis);
        return false;
    }
    log_ac(sis, config_dosyasi);
    config_ozeti_yazdir(sis);
    return true;
}

// Thread'leri baslatir, sure sonuna kadar calistirir ve ozet yazdirir
static void simulasyon_calistir(Sistem *sis) {
    ThreadArg arglar[MAX_THREADS];
    int olusturulan_thread[MAX_THREADS];
    int i;
    long bitis_ms;

    // Ctrl+C ile erken durdurma destegi
    g_durdur = 0;
    signal(SIGINT, sinyal_yakala);

    sis->baslangic_ms = simdiki_zaman_ms();
    printf("=== Uretici-Tuketici ve Deadlock Tespit Simulasyonu Basladi ===\n");
    log_yaz(sis, "Config: %s, sure=%d sn", sis->config_yolu, sis->calisma_suresi_sn);

    // 1) Deadlock izleme (monitor) thread'ini baslat
    if (pthread_create(&sis->monitor_tid, NULL, deadlock_monitor_thread, sis) == 0) {
        sis->monitor_aktif = 1;
    } else {
        fprintf(stderr, "Uyari: Deadlock izleme thread'i olusturulamadi.\n");
    }

    // 2) Uretici, tuketici ve donusturucu thread'leri baslat
    for (i = 0; i < sis->thread_sayisi; i++) {
        void *(*fonk)(void *) = NULL;
        olusturulan_thread[i] = 0;
        arglar[i].sis = sis;
        arglar[i].thread_idx = i;

        if (sis->threadler[i].tur == TUR_URETICI) {
            fonk = uretici_thread;
        } else if (sis->threadler[i].tur == TUR_TUKETICI) {
            fonk = tuketici_thread;
        } else {
            fonk = donusturucu_thread;
        }

        if (pthread_create(&sis->threadler[i].tid, NULL, fonk, &arglar[i]) == 0) {
            olusturulan_thread[i] = 1;
        } else {
            fprintf(stderr, "Hata: %s thread'i olusturulamadi.\n", sis->threadler[i].ad);
        }
    }

    // 3) Config'te belirtilen sure dolana kadar bekle
    bitis_ms = sis->baslangic_ms + (long)sis->calisma_suresi_sn * 1000L;
    while (sis->calisiyor && !g_durdur && simdiki_zaman_ms() < bitis_ms) {
        ms_uyu(100);
    }

    // 4) Sure doldu: tum thread'leri durdur ve bekleyenleri uyandir
    sis->calisiyor = 0;
    log_yaz(sis, "Calisma suresi doldu, thread'ler kapatiliyor...");

    for (i = 0; i < sis->tampon_sayisi; i++) {
        pthread_mutex_lock(&sis->tamponlar[i].kilit);
        pthread_cond_broadcast(&sis->tamponlar[i].dolu_degil);
        pthread_cond_broadcast(&sis->tamponlar[i].bos_degil);
        pthread_mutex_unlock(&sis->tamponlar[i].kilit);
    }

    // 5) Once isci thread'lerin, sonra izleme thread'inin bitmesini bekle
    for (i = 0; i < sis->thread_sayisi; i++) {
        if (olusturulan_thread[i]) {
            pthread_join(sis->threadler[i].tid, NULL);
        }
    }
    if (sis->monitor_aktif) {
        pthread_join(sis->monitor_tid, NULL);
    }

    printf("=== CALISMA SURESI DOLDU, SIMULASYON BITTI ===\n");
    log_yaz(sis, "Simulasyon duzgun sekilde sonlandi.");
    metrikleri_yazdir(sis);
}

// Acilan log dosyasini ve senkronizasyon nesnelerini temizler
static void simulasyon_temizle(Sistem *sis) {
    log_kapat(sis);
    sistem_temizle(sis);
}

int main(int argc, char *argv[]) {
    Sistem sis;

    if (argc < 2) {
        fprintf(stderr, "Kullanim: %s <config_dosyasi>\n", argv[0]);
        fprintf(stderr, "Ornek   : %s configs/deney1.cfg\n", argv[0]);
        return 1;
    }

    if (!simulasyon_hazirla(&sis, argv[1])) {
        fprintf(stderr, "Simulasyon baslatilamadi. Config dosyasi: %s\n", argv[1]);
        return 1;
    }

    simulasyon_calistir(&sis);
    simulasyon_temizle(&sis);
    return 0;
}
