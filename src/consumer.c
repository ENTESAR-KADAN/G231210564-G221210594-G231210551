#include "../common/utils.h"

// Sadece tuketim yapan thread fonksiyonu (A>C1 gibi).
// Tampon bossa veri gelene kadar bekler, veri alinca silip islem suresi kadar uyur.
void *tuketici_thread(void *arg) {
    ThreadArg *targ = (ThreadArg *)arg;
    Sistem *sis = targ->sis;
    IsParcacigi *th = &sis->threadler[targ->thread_idx];
    Tampon *girdi;

    if (th->girdi_idx < 0) {
        log_yaz(sis, "Hata: %s icin girdi tamponu tanimli degil.", th->ad);
        return NULL;
    }

    girdi = &sis->tamponlar[th->girdi_idx];
    log_thread_yaz(sis, th->renk_indeksi, "Tuketici %s basladi (girdi=%s, sure=%dms)",
                   th->ad, girdi->ad, th->aralik_ms);

    while (sis->calisiyor) {
        int alinan_deger;

        // 1) Kritik bolge kilidini al
        if (!kaynak_kilitle_takip(sis, th, th->girdi_idx, 0)) {
            break;
        }

        // 2) Tampon bossa veri gelene kadar bekle
        if (tampon_bos_mu(girdi)) {
            long bloke_bas = simdiki_zaman_ms();
            takip_bekleme_basla(sis, th->id, th->girdi_idx);

            while (tampon_bos_mu(girdi) && sis->calisiyor) {
                struct timespec ts;
                mutlak_zaman_ekle_ms(&ts, 200);
                pthread_cond_timedwait(&girdi->bos_degil, &girdi->kilit, &ts);
            }

            long sure = simdiki_zaman_ms() - bloke_bas;
            th->bloke_sayisi++;
            th->bloke_toplam_ms += sure;
            th->bekleme_sayisi++;
            th->bekleme_toplam_ms += sure;
            takip_bekleme_bitir(sis, th->id);
        }

        if (!sis->calisiyor) {
            kaynak_birak_takip(sis, th, th->girdi_idx);
            break;
        }

        // 3) Ogeyi dairesel diziden cikar ve ureticilere yer acildigini bildir
        alinan_deger = tampon_cikar_icerik(girdi);
        th->tuketilen++;

        log_thread_yaz(sis, th->renk_indeksi,
                       "%s <- %s tamponundan oge tuketildi (deger=%d, dolu=%d/%d)",
                       th->ad, girdi->ad, alinan_deger, girdi->sayi, girdi->kapasite);

        pthread_cond_signal(&girdi->dolu_degil);

        // 4) Kilidi birak ve isleme suresini simule et
        kaynak_birak_takip(sis, th, th->girdi_idx);
        ms_uyu(th->aralik_ms);
    }

    log_thread_yaz(sis, th->renk_indeksi, "Tuketici %s sonlandi (tuketilen=%ld)",
                   th->ad, th->tuketilen);
    return NULL;
}

// Hem tuketip hem ureten thread fonksiyonu (B>C3>A gibi).
// Once girdi tamponundan veri alir, sonra cikti tamponuna ekler.
void *donusturucu_thread(void *arg) {
    ThreadArg *targ = (ThreadArg *)arg;
    Sistem *sis = targ->sis;
    IsParcacigi *th = &sis->threadler[targ->thread_idx];
    Tampon *girdi;
    Tampon *cikti;

    if (th->girdi_idx < 0 || th->cikti_idx < 0) {
        log_yaz(sis, "Hata: %s icin girdi/cikti tamponu tanimli degil.", th->ad);
        return NULL;
    }

    girdi = &sis->tamponlar[th->girdi_idx];
    cikti = &sis->tamponlar[th->cikti_idx];
    log_thread_yaz(sis, th->renk_indeksi, "Donusturucu %s basladi (%s -> %s -> %s, sure=%dms)",
                   th->ad, girdi->ad, th->ad, cikti->ad, th->aralik_ms);

    while (sis->calisiyor) {
        int veri;

        // 1) Girdi tamponunun kilidini al ve bossa bekle
        if (!kaynak_kilitle_takip(sis, th, th->girdi_idx, 0)) {
            break;
        }

        if (tampon_bos_mu(girdi)) {
            long bloke_bas = simdiki_zaman_ms();
            takip_bekleme_basla(sis, th->id, th->girdi_idx);

            while (tampon_bos_mu(girdi) && sis->calisiyor) {
                struct timespec ts;
                mutlak_zaman_ekle_ms(&ts, 200);
                pthread_cond_timedwait(&girdi->bos_degil, &girdi->kilit, &ts);
            }

            long sure = simdiki_zaman_ms() - bloke_bas;
            th->bloke_sayisi++;
            th->bloke_toplam_ms += sure;
            th->bekleme_sayisi++;
            th->bekleme_toplam_ms += sure;
            takip_bekleme_bitir(sis, th->id);
        }

        if (!sis->calisiyor) {
            kaynak_birak_takip(sis, th, th->girdi_idx);
            break;
        }

        veri = tampon_cikar_icerik(girdi);
        th->tuketilen++;

        log_thread_yaz(sis, th->renk_indeksi,
                       "%s <- %s tamponundan tuketti (deger=%d, dolu=%d/%d)",
                       th->ad, girdi->ad, veri, girdi->sayi, girdi->kapasite);

        pthread_cond_signal(&girdi->dolu_degil);
        kaynak_birak_takip(sis, th, th->girdi_idx);

        // 2) Mantiksal bagimliligi kaydet (A->B ve B->A dongulerini izlemek icin)
        takip_mantiksal_guncelle(sis, th->id, th->girdi_idx, th->cikti_idx);

        // 3) Cikti tamponunun kilidini al ve doluysa bekle
        if (!kaynak_kilitle_takip(sis, th, th->cikti_idx, 0)) {
            takip_mantiksal_guncelle(sis, th->id, -1, -1);
            break;
        }

        if (tampon_dolu_mu(cikti)) {
            long bloke_bas = simdiki_zaman_ms();
            takip_bekleme_basla(sis, th->id, th->cikti_idx);

            while (tampon_dolu_mu(cikti) && sis->calisiyor) {
                struct timespec ts;
                mutlak_zaman_ekle_ms(&ts, 200);
                pthread_cond_timedwait(&cikti->dolu_degil, &cikti->kilit, &ts);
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
            takip_mantiksal_guncelle(sis, th->id, -1, -1);
            break;
        }

        // 4) Veriyi cikti tamponuna yaz ve mantiksal bagimliligi temizle
        tampon_ekle_icerik(cikti, veri);
        th->uretilen++;

        log_thread_yaz(sis, th->renk_indeksi,
                       "%s -> %s tamponuna uretti (deger=%d, dolu=%d/%d)",
                       th->ad, cikti->ad, veri, cikti->sayi, cikti->kapasite);

        pthread_cond_signal(&cikti->bos_degil);
        kaynak_birak_takip(sis, th, th->cikti_idx);
        takip_mantiksal_guncelle(sis, th->id, -1, -1);

        // 5) Islem araligi kadar bekle
        ms_uyu(th->aralik_ms);
    }

    log_thread_yaz(sis, th->renk_indeksi, "Donusturucu %s sonlandi (tuketilen=%ld, uretilen=%ld)",
                   th->ad, th->tuketilen, th->uretilen);
    return NULL;
}
