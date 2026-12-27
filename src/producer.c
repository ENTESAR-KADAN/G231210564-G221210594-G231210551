#include "../common/utils.h"

// Cift kilitli uretici (orn: P1>A&B ve P3>B&A).
// Deney 3'te zit sirada kilit alarak yapay deadlock olusturmak icin kullanilir.
static void cift_kilitli_uretim_adimi(Sistem *sis, IsParcacigi *th) {
    int idx1 = th->cikti_idx;
    int idx2 = th->ikinci_cikti_idx;
    Tampon *t1 = &sis->tamponlar[idx1];
    Tampon *t2 = &sis->tamponlar[idx2];

    // 1) Ilk tampon kilidini al
    if (!kaynak_kilitle_takip(sis, th, idx1, DEADLOCK_ESIK_MS)) {
        return;
    }

    // Zit sirali diger thread'in kendi ilk kilidini almasina firsat ver
    ms_uyu(5);

    // 2) Ikinci tampon kilidini almaya calis
    if (!kaynak_kilitle_takip(sis, th, idx2, DEADLOCK_ESIK_MS)) {
        // Deadlock kurtarma istendi veya zaman asimi oldu; ilk kilidi birakip tekrar dene
        log_thread_yaz(sis, th->renk_indeksi,
                       "%s, %s kilidini alamadi -> kurtarma icin %s kilidini birakiyor",
                       th->ad, t2->ad, t1->ad);
        th->deadlock_kurtarma++;
        pthread_mutex_lock(&sis->takip_kilit);
        sis->kurtarma_sayisi++;
        pthread_mutex_unlock(&sis->takip_kilit);

        kaynak_birak_takip(sis, th, idx1);
        ms_uyu(10 + (th->id % 5) * 3);
        return;
    }

    // 3) Iki kilit de bizde: yer varsa her iki tampona yeni oge ekle
    if (!tampon_dolu_mu(t1) && !tampon_dolu_mu(t2)) {
        int val1 = sonraki_oge_degeri(sis);
        int val2 = sonraki_oge_degeri(sis);

        tampon_ekle_icerik(t1, val1);
        tampon_ekle_icerik(t2, val2);
        th->uretilen += 2;

        log_thread_yaz(sis, th->renk_indeksi,
                       "%s -> %s (deger=%d, dolu=%d/%d) ve %s (deger=%d, dolu=%d/%d) tamponlarina uretti",
                       th->ad,
                       t1->ad, val1, t1->sayi, t1->kapasite,
                       t2->ad, val2, t2->sayi, t2->kapasite);

        // Tuketicilere veri geldigini bildir
        pthread_cond_signal(&t1->bos_degil);
        pthread_cond_signal(&t2->bos_degil);
    } else {
        log_thread_yaz(sis, th->renk_indeksi,
                       "%s: %s veya %s dolu oldugu icin bekliyor (%s=%d/%d, %s=%d/%d)",
                       th->ad, t1->ad, t2->ad,
                       t1->ad, t1->sayi, t1->kapasite,
                       t2->ad, t2->sayi, t2->kapasite);
    }

    // 4) Kilitleri alinan siranin tersinde birak
    kaynak_birak_takip(sis, th, idx2);
    kaynak_birak_takip(sis, th, idx1);
}

// Normal uretici thread fonksiyonu (P1>A gibi).
// Belirlenen aralikta tam sayi uretip hedef tampona ekler.
void *uretici_thread(void *arg) {
    ThreadArg *targ = (ThreadArg *)arg;
    Sistem *sis = targ->sis;
    IsParcacigi *th = &sis->threadler[targ->thread_idx];
    Tampon *t;

    if (th->cikti_idx < 0) {
        log_yaz(sis, "Hata: %s icin cikti tamponu tanimli degil.", th->ad);
        return NULL;
    }

    t = &sis->tamponlar[th->cikti_idx];
    log_thread_yaz(sis, th->renk_indeksi, "Uretici %s basladi (aralik=%dms)", th->ad, th->aralik_ms);

    while (sis->calisiyor) {
        if (th->cift_kilit) {
            cift_kilitli_uretim_adimi(sis, th);
            ms_uyu(th->aralik_ms);
            continue;
        }

        // 1) Kritik bolgeye girmeden once kilidi al
        if (!kaynak_kilitle_takip(sis, th, th->cikti_idx, 0)) {
            break;
        }

        // 2) Tampon doluysa yer acilana kadar bekle
        if (tampon_dolu_mu(t)) {
            long bloke_bas = simdiki_zaman_ms();
            takip_bekleme_basla(sis, th->id, th->cikti_idx);

            while (tampon_dolu_mu(t) && sis->calisiyor) {
                struct timespec ts;
                mutlak_zaman_ekle_ms(&ts, 200);
                pthread_cond_timedwait(&t->dolu_degil, &t->kilit, &ts);
            }

            long sure = simdiki_zaman_ms() - bloke_bas;
            th->bloke_sayisi++;
            th->bloke_toplam_ms += sure;
            th->bekleme_sayisi++;
            th->bekleme_toplam_ms += sure;
            takip_bekleme_bitir(sis, th->id);
        }

        if (!sis->calisiyor) {
            kaynak_birak_takip(sis, th, th->cikti_idx);
            break;
        }

        // 3) Yeni oge uret ve dairesel diziye ekle
        int deger = sonraki_oge_degeri(sis);
        tampon_ekle_icerik(t, deger);
        th->uretilen++;

        log_thread_yaz(sis, th->renk_indeksi,
                       "%s -> %s tamponuna oge uretildi (deger=%d, dolu=%d/%d)",
                       th->ad, t->ad, deger, t->sayi, t->kapasite);

        // Bos tampon bekleyen bir tuketici varsa uyandir
        pthread_cond_signal(&t->bos_degil);

        // 4) Kilidi birak ve uretim araligi kadar bekle
        kaynak_birak_takip(sis, th, th->cikti_idx);
        ms_uyu(th->aralik_ms);
    }

    log_thread_yaz(sis, th->renk_indeksi, "Uretici %s sonlandi (uretilen=%ld)", th->ad, th->uretilen);
    return NULL;
}
