#include "../common/utils.h"

#include <stdio.h>
#include <string.h>

// Terminal uyari renkleri
static const char *renk_deadlock = "\x1b[1;31m"; // kalin kirmizi
static const char *renk_bloke    = "\x1b[33m";   // sari

// Bekleme Grafigi (Wait-for Graph) uzerinde DFS ile dongu arama.
// durum[i]: 0 = ziyaret edilmedi, 1 = aktif aramada, 2 = tamamlandi.
static int dongu_ara_dfs(int n, int graf[MAX_THREADS][MAX_THREADS],
                         int u, int durum[MAX_THREADS], int ebeveyn[MAX_THREADS],
                         int *dongu_bas, int *dongu_son) {
    int v;
    durum[u] = 1;

    for (v = 0; v < n; v++) {
        if (!graf[u][v]) {
            continue;
        }
        if (durum[v] == 1) {
            // Geri kenar bulundu -> dongusel bekleme (deadlock) var
            *dongu_bas = v;
            *dongu_son = u;
            return 1;
        }
        if (durum[v] == 0) {
            ebeveyn[v] = u;
            if (dongu_ara_dfs(n, graf, v, durum, ebeveyn, dongu_bas, dongu_son)) {
                return 1;
            }
        }
    }

    durum[u] = 2;
    return 0;
}

// Dongu icindeki thread'leri okunabilir bir zincire cevirir
static void dongu_metni_olustur(Sistem *sis, int beklenen[MAX_THREADS],
                                int ebeveyn[MAX_THREADS],
                                int dongu_bas, int dongu_son,
                                char *cikti, size_t cikti_boyut) {
    int zincir[MAX_THREADS];
    int uzunluk = 0;
    int cur = dongu_son;
    int i;
    size_t pos = 0;

    while (cur != -1 && uzunluk < MAX_THREADS) {
        zincir[uzunluk++] = cur;
        if (cur == dongu_bas) {
            break;
        }
        cur = ebeveyn[cur];
    }

    cikti[0] = '\0';
    for (i = uzunluk - 1; i >= 0; i--) {
        int tid = zincir[i];
        int bek = beklenen[tid];
        const char *kaynak_ad = (bek >= 0) ? sis->tamponlar[bek].ad : "?";
        int yazilan = snprintf(cikti + pos, cikti_boyut - pos,
                               "%s(bekliyor:%s) -> ", sis->threadler[tid].ad, kaynak_ad);
        if (yazilan > 0 && (size_t)yazilan < cikti_boyut - pos) {
            pos += (size_t)yazilan;
        } else {
            break;
        }
    }

    snprintf(cikti + pos, cikti_boyut - pos, "%s", sis->threadler[dongu_bas].ad);
}

// 1) Mutex/kilit tabanli gercek deadlock kontrolu (orn: Deney 3'te A->B ve B->A)
static void mutex_deadlock_kontrol(Sistem *sis) {
    int n = sis->thread_sayisi;
    int tutulan[MAX_THREADS][MAX_BUFFERS];
    int beklenen[MAX_THREADS];
    int graf[MAX_THREADS][MAX_THREADS];
    int durum[MAX_THREADS];
    int ebeveyn[MAX_THREADS];
    int i, j, r;
    int dongu_bas = -1, dongu_son = -1;

    // Kilidi kisa tutup anlik kopya aliyoruz; log yazarken kilit tutmuyoruz
    pthread_mutex_lock(&sis->takip_kilit);
    memcpy(tutulan, sis->tutulan_kaynak, sizeof(tutulan));
    memcpy(beklenen, sis->beklenen_kaynak, sizeof(beklenen));
    pthread_mutex_unlock(&sis->takip_kilit);

    memset(graf, 0, sizeof(graf));
    memset(durum, 0, sizeof(durum));
    for (i = 0; i < n; i++) {
        ebeveyn[i] = -1;
    }

    // thread i, r kaynagini bekliyor ve thread j o kaynagi tutuyorsa i -> j kenari ekle
    for (i = 0; i < n; i++) {
        r = beklenen[i];
        if (r < 0 || r >= sis->tampon_sayisi) {
            continue;
        }
        for (j = 0; j < n; j++) {
            if (i != j && tutulan[j][r]) {
                graf[i][j] = 1;
            }
        }
    }

    for (i = 0; i < n; i++) {
        if (durum[i] == 0 && dongu_ara_dfs(n, graf, i, durum, ebeveyn, &dongu_bas, &dongu_son)) {
            char zincir[512];
            dongu_metni_olustur(sis, beklenen, ebeveyn, dongu_bas, dongu_son,
                                zincir, sizeof(zincir));

            pthread_mutex_lock(&sis->takip_kilit);
            sis->deadlock_sayisi++;
            // Dongudeki bir thread'e kurtarma sinyali gonder ki sistem donmasin
            sis->kurtarma_istegi[dongu_son] = 1;
            pthread_mutex_unlock(&sis->takip_kilit);

            log_renkli_yaz(sis, renk_deadlock,
                           "[DEADLOCK TESPIT] Dongusel bekleme! %s (kurtarma: %s)",
                           zincir, sis->threadler[dongu_son].ad);
            break;
        }
    }
}

// Tamponun dolu olup olmadigini kilit siralamasini bozmadan trylock ile kontrol eder
static int tampon_dolu_mu_guvenli(Sistem *sis, int idx) {
    int dolu = 0;
    if (pthread_mutex_trylock(&sis->tamponlar[idx].kilit) == 0) {
        dolu = tampon_dolu_mu(&sis->tamponlar[idx]) ? 1 : 0;
        pthread_mutex_unlock(&sis->tamponlar[idx].kilit);
    }
    return dolu;
}

// 2) Donusturucu thread'ler arasinda tampon kaynakli dongusel bekleme kontrolu
static void mantiksal_dongu_kontrol(Sistem *sis, long *son_uyari_ms) {
    int n = sis->thread_sayisi;
    int m_tut[MAX_THREADS];
    int m_bek[MAX_THREADS];
    int i, j;
    long simdi = simdiki_zaman_ms();

    // Ayni durumu her 100ms'de tekrar saymamak icin kisa bir soguma suresi
    if (simdi - *son_uyari_ms < 500) {
        return;
    }

    pthread_mutex_lock(&sis->takip_kilit);
    memcpy(m_tut, sis->mantiksal_tutulan, sizeof(m_tut));
    memcpy(m_bek, sis->mantiksal_beklenen, sizeof(m_bek));
    pthread_mutex_unlock(&sis->takip_kilit);

    for (i = 0; i < n; i++) {
        if (m_tut[i] < 0 || m_bek[i] < 0) {
            continue;
        }
        if (!tampon_dolu_mu_guvenli(sis, m_bek[i])) {
            continue;
        }

        for (j = i + 1; j < n; j++) {
            if (m_tut[j] < 0 || m_bek[j] < 0) {
                continue;
            }
            if (!tampon_dolu_mu_guvenli(sis, m_bek[j])) {
                continue;
            }

            // Karsilikli bekleme: i (X -> Y bekliyor) ve j (Y -> X bekliyor)
            if (m_tut[i] == m_bek[j] && m_bek[i] == m_tut[j]) {
                *son_uyari_ms = simdi;
                pthread_mutex_lock(&sis->takip_kilit);
                sis->deadlock_sayisi++;
                sis->mantiksal_deadlock++;
                pthread_mutex_unlock(&sis->takip_kilit);

                log_renkli_yaz(sis, renk_deadlock,
                               "[DEADLOCK TESPIT - DONGUSEL TAMPON] %s(%s->%s) <-> %s(%s->%s)",
                               sis->threadler[i].ad,
                               sis->tamponlar[m_tut[i]].ad, sis->tamponlar[m_bek[i]].ad,
                               sis->threadler[j].ad,
                               sis->tamponlar[m_tut[j]].ad, sis->tamponlar[m_bek[j]].ad);
                return;
            }
        }
    }
}

// 3) Uzun sureli bloke olmus thread kontrolu
static void uzun_bloke_kontrol(Sistem *sis) {
    int i;
    long simdi = simdiki_zaman_ms();

    for (i = 0; i < sis->thread_sayisi; i++) {
        long bas;
        int uyarildi;
        int bek;

        pthread_mutex_lock(&sis->takip_kilit);
        bas = sis->bekleme_baslangic_ms[i];
        uyarildi = sis->bloke_uyarildi[i];
        bek = sis->beklenen_kaynak[i];
        if (bas > 0 && !uyarildi && (simdi - bas) >= BLOKE_UYARI_ESIK_MS) {
            sis->bloke_uyarildi[i] = 1;
            sis->uzun_bloke_sayisi++;
            pthread_mutex_unlock(&sis->takip_kilit);

            log_renkli_yaz(sis, renk_bloke,
                           "[BLOKE UYARISI] %s, %s kaynagi icin %ld ms'dir bekliyor",
                           sis->threadler[i].ad,
                           (bek >= 0) ? sis->tamponlar[bek].ad : "?",
                           simdi - bas);
        } else {
            pthread_mutex_unlock(&sis->takip_kilit);
        }
    }
}

// Ayri izleme (monitor) thread'i. Belirli araliklarla kilitlenme kontrolu yapar.
void *deadlock_monitor_thread(void *arg) {
    Sistem *sis = (Sistem *)arg;
    long son_mantiksal_uyari_ms = 0;

    log_yaz(sis, "Deadlock izleme thread'i basladi (kontrol araligi=%dms)", MONITOR_ARALIK_MS);

    while (sis->calisiyor) {
        ms_uyu(MONITOR_ARALIK_MS);
        if (!sis->calisiyor) {
            break;
        }
        mutex_deadlock_kontrol(sis);
        mantiksal_dongu_kontrol(sis, &son_mantiksal_uyari_ms);
        uzun_bloke_kontrol(sis);
    }

    log_yaz(sis, "Deadlock izleme thread'i sonlandi");
    return NULL;
}
