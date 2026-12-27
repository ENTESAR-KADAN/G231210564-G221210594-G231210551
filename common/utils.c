#include "utils.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// Basit ANSI renk kodlari (her thread terminalde farkli renkte yazsin)
static const char *renk_tablosu[] = {
    "\x1b[32m", // yesil
    "\x1b[36m", // camgobegi
    "\x1b[34m", // mavi
    "\x1b[35m", // mor
    "\x1b[33m", // sari
    "\x1b[92m", // parlak yesil
    "\x1b[96m", // parlak camgobegi
    "\x1b[94m", // parlak mavi
    "\x1b[95m", // parlak mor
    "\x1b[93m", // parlak sari
    "\x1b[31m", // kirmizi
    "\x1b[91m", // parlak kirmizi
    "\x1b[37m", // acik gri
    "\x1b[90m"  // koyu gri
};

static const char *renk_sifirla = "\x1b[0m";

static const char *renk_getir(int idx) {
    int n = (int)(sizeof(renk_tablosu) / sizeof(renk_tablosu[0]));
    if (idx < 0) {
        idx = 0;
    }
    return renk_tablosu[idx % n];
}

// ---------------- Zaman ve uyku yardimcilari ----------------

// Monotonik saat ile ms cinsinden zaman doner
long simdiki_zaman_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)(ts.tv_sec * 1000L + ts.tv_nsec / 1000000L);
}

// Program basladigindan beri gecen sure (ms)
long gecen_sure_ms(const Sistem *sis) {
    return simdiki_zaman_ms() - sis->baslangic_ms;
}

// Belirtilen milisaniye kadar uyumak icin nanosleep kullanir
void ms_uyu(int ms) {
    struct timespec req;
    if (ms <= 0) {
        return;
    }
    req.tv_sec = ms / 1000;
    req.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&req, &req) == -1 && errno == EINTR) {
        // Sinyal gelirse kalan sureyi tamamla
    }
}

// pthread_cond_timedwait icin simdiki zamana ek_ms ekleyerek timespec doldurur
void mutlak_zaman_ekle_ms(struct timespec *ts, int ek_ms) {
    clock_gettime(CLOCK_REALTIME, ts);
    ts->tv_sec += ek_ms / 1000;
    ts->tv_nsec += (long)(ek_ms % 1000) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec += 1;
        ts->tv_nsec -= 1000000000L;
    }
}

// ---------------- String yardimcilari ----------------

// Bastaki ve sondaki bosluklari temizler
static char *kirp(char *s) {
    char *son;
    while (*s != '\0' && isspace((unsigned char)*s)) {
        s++;
    }
    if (*s == '\0') {
        return s;
    }
    son = s + strlen(s) - 1;
    while (son > s && isspace((unsigned char)*son)) {
        *son = '\0';
        son--;
    }
    return s;
}

// Yorum satirlarini ("//" ve "#") keser
static void yorum_temizle(char *satir) {
    char *p = strstr(satir, "//");
    if (p != NULL) {
        *p = '\0';
    }
    p = strchr(satir, '#');
    if (p != NULL) {
        *p = '\0';
    }
}

// ---------------- Loglama ----------------

// Config dosya adindan log dosya yolunu olusturur (orn: logs/deney1.log)
int log_ac(Sistem *sis, const char *config_yolu) {
    const char *dosya_adi;
    const char *uzanti;
    char temel_ad[128];
    char log_yolu[MAX_PATH_LEN];
    size_t len;

    // logs klasoru yoksa olustur
    mkdir("logs", 0755);

    dosya_adi = strrchr(config_yolu, '/');
    if (dosya_adi != NULL) {
        dosya_adi++;
    } else {
        dosya_adi = config_yolu;
    }

    strncpy(temel_ad, dosya_adi, sizeof(temel_ad) - 1);
    temel_ad[sizeof(temel_ad) - 1] = '\0';

    uzanti = strrchr(temel_ad, '.');
    if (uzanti != NULL) {
        len = (size_t)(uzanti - temel_ad);
        temel_ad[len] = '\0';
    }

    snprintf(log_yolu, sizeof(log_yolu), "logs/%s.log", temel_ad);
    sis->log_dosya = fopen(log_yolu, "w");
    if (sis->log_dosya == NULL) {
        // logs klasoru acilamazsa mevcut dizine yazmayi dene
        sis->log_dosya = fopen("simulasyon.log", "w");
        if (sis->log_dosya == NULL) {
            fprintf(stderr, "Uyari: Log dosyasi acilamadi, sadece ekrana yazilacak.\n");
            return -1;
        }
        printf("Log dosyasi: simulasyon.log\n");
    } else {
        printf("Log dosyasi: %s\n", log_yolu);
    }

    return 0;
}

void log_kapat(Sistem *sis) {
    pthread_mutex_lock(&sis->log_kilit);
    if (sis->log_dosya != NULL) {
        fflush(sis->log_dosya);
        fclose(sis->log_dosya);
        sis->log_dosya = NULL;
    }
    pthread_mutex_unlock(&sis->log_kilit);
}

// Ortak log yazici: terminale renkli, dosyaya duz metin yazar
static void log_yaz_ic(Sistem *sis, const char *renk_kodu, const char *format, va_list args) {
    va_list dosya_args;
    long t_ms = gecen_sure_ms(sis);

    va_copy(dosya_args, args);

    // Log kilidi altinda yaziyoruz ki thread ciktilari birbirine karismasin
    pthread_mutex_lock(&sis->log_kilit);

    if (renk_kodu != NULL) {
        printf("%s", renk_kodu);
    }
    printf("[t=%ldms] ", t_ms);
    vprintf(format, args);
    if (renk_kodu != NULL) {
        printf("%s", renk_sifirla);
    }
    printf("\n");
    fflush(stdout);

    if (sis->log_dosya != NULL) {
        fprintf(sis->log_dosya, "[t=%ldms] ", t_ms);
        vfprintf(sis->log_dosya, format, dosya_args);
        fprintf(sis->log_dosya, "\n");
    }

    pthread_mutex_unlock(&sis->log_kilit);
    va_end(dosya_args);
}

// Renksiz genel sistem logu
void log_yaz(Sistem *sis, const char *format, ...) {
    va_list args;
    va_start(args, format);
    log_yaz_ic(sis, NULL, format, args);
    va_end(args);
}

// Thread'in kendi rengiyle log yazar (orn: P1 yesil, C1 camgobegi)
void log_thread_yaz(Sistem *sis, int renk_idx, const char *format, ...) {
    va_list args;
    va_start(args, format);
    log_yaz_ic(sis, renk_getir(renk_idx), format, args);
    va_end(args);
}

// Ozel renkli log (deadlock uyarisi kirmizi, bloke uyarisi sari gibi)
void log_renkli_yaz(Sistem *sis, const char *renk_kodu, const char *format, ...) {
    va_list args;
    va_start(args, format);
    log_yaz_ic(sis, renk_kodu, format, args);
    va_end(args);
}

// ---------------- Sistem baslatma / temizleme ----------------

void sistem_baslat(Sistem *sis) {
    int i, j;

    memset(sis, 0, sizeof(Sistem));
    sis->calisma_suresi_sn = 10;
    sis->calisiyor = 1;
    sis->sonraki_deger = 1;

    pthread_mutex_init(&sis->log_kilit, NULL);
    pthread_mutex_init(&sis->takip_kilit, NULL);
    pthread_mutex_init(&sis->sayac_kilit, NULL);

    for (i = 0; i < MAX_THREADS; i++) {
        sis->beklenen_kaynak[i] = -1;
        sis->mantiksal_tutulan[i] = -1;
        sis->mantiksal_beklenen[i] = -1;
        sis->bekleme_baslangic_ms[i] = 0;
        sis->bloke_uyarildi[i] = 0;
        sis->kurtarma_istegi[i] = 0;
        for (j = 0; j < MAX_BUFFERS; j++) {
            sis->tutulan_kaynak[i][j] = 0;
        }
        sis->threadler[i].girdi_idx = -1;
        sis->threadler[i].cikti_idx = -1;
        sis->threadler[i].ikinci_cikti_idx = -1;
        sis->threadler[i].aralik_ms = 10;
        sis->threadler[i].renk_indeksi = i;
    }
}

void sistem_temizle(Sistem *sis) {
    int i;
    for (i = 0; i < sis->tampon_sayisi; i++) {
        pthread_cond_destroy(&sis->tamponlar[i].dolu_degil);
        pthread_cond_destroy(&sis->tamponlar[i].bos_degil);
        pthread_mutex_destroy(&sis->tamponlar[i].kilit);
    }
    pthread_mutex_destroy(&sis->sayac_kilit);
    pthread_mutex_destroy(&sis->takip_kilit);
    pthread_mutex_destroy(&sis->log_kilit);
}

// Ureticilerin sirali tamsayi degeri almasi icin guvenli sayac
int sonraki_oge_degeri(Sistem *sis) {
    int val;
    pthread_mutex_lock(&sis->sayac_kilit);
    val = sis->sonraki_deger++;
    pthread_mutex_unlock(&sis->sayac_kilit);
    return val;
}

// ---------------- Arama ve ekleme yardimcilari ----------------

int tampon_bul(const Sistem *sis, const char *ad) {
    int i;
    for (i = 0; i < sis->tampon_sayisi; i++) {
        if (strcmp(sis->tamponlar[i].ad, ad) == 0) {
            return i;
        }
    }
    return -1;
}

int thread_bul(const Sistem *sis, const char *ad) {
    int i;
    for (i = 0; i < sis->thread_sayisi; i++) {
        if (strcmp(sis->threadler[i].ad, ad) == 0) {
            return i;
        }
    }
    return -1;
}

// Tamponu baslatir (queue_init mantigi)
void tampon_baslat(Tampon *t, const char *ad, int kapasite) {
    strncpy(t->ad, ad, MAX_NAME_LEN - 1);
    t->ad[MAX_NAME_LEN - 1] = '\0';
    t->kapasite = kapasite;
    t->bas = 0;
    t->son = 0;
    t->sayi = 0;
    t->uretilen_sayisi = 0;
    t->tuketilen_sayisi = 0;
    pthread_mutex_init(&t->kilit, NULL);
    pthread_cond_init(&t->dolu_degil, NULL);
    pthread_cond_init(&t->bos_degil, NULL);
}

// Yeni tampon olusturur (A[22] gibi satirlar icin)
static int tampon_ekle(Sistem *sis, const char *ad, int kapasite) {
    int mevcut = tampon_bul(sis, ad);
    if (mevcut >= 0) {
        return mevcut;
    }
    if (sis->tampon_sayisi >= MAX_BUFFERS) {
        fprintf(stderr, "Hata: Maksimum tampon sayisi asildi (%d).\n", MAX_BUFFERS);
        return -1;
    }
    if (kapasite <= 0) {
        fprintf(stderr, "Hata: %s tamponunun boyutu pozitif olmali.\n", ad);
        return -1;
    }
    if (kapasite > MAX_BUFFER_CAP) {
        fprintf(stderr, "Uyari: %s boyutu %d ile sinirlandirildi.\n", ad, MAX_BUFFER_CAP);
        kapasite = MAX_BUFFER_CAP;
    }

    tampon_baslat(&sis->tamponlar[sis->tampon_sayisi], ad, kapasite);
    return sis->tampon_sayisi++;
}

// Yeni thread kaydi olusturur
static int thread_ekle(Sistem *sis, const char *ad, ThreadTuru tur) {
    IsParcacigi *th;
    int mevcut = thread_bul(sis, ad);
    if (mevcut >= 0) {
        return mevcut;
    }
    if (sis->thread_sayisi >= MAX_THREADS) {
        fprintf(stderr, "Hata: Maksimum thread sayisi asildi (%d).\n", MAX_THREADS);
        return -1;
    }

    th = &sis->threadler[sis->thread_sayisi];
    th->id = sis->thread_sayisi;
    strncpy(th->ad, ad, MAX_NAME_LEN - 1);
    th->ad[MAX_NAME_LEN - 1] = '\0';
    th->tur = tur;
    th->renk_indeksi = th->id;
    th->girdi_idx = -1;
    th->cikti_idx = -1;
    th->ikinci_cikti_idx = -1;
    th->cift_kilit = 0;
    th->aralik_ms = 10;

    return sis->thread_sayisi++;
}

// ---------------- Config Parser ----------------

// Desteklenen satir tipleri:
//   A[22]        -> tampon tanimi
//   t:20         -> calisma suresi (saniye)
//   P1>A         -> uretici (P1, A tamponuna uretir)
//   P1>A&B       -> cift kilitli uretici (once A, sonra B kilidini alir)
//   A>C1         -> tuketici (C1, A tamponundan tuketir)
//   B>C3>A       -> donusturucu (C3, B'den tuketir ve A'ya uretir)
//   P1:10        -> P1'in calisma araligi (ms)
//   C1:10        -> C1'in calisma araligi (ms)
int config_yukle(Sistem *sis, const char *dosya_yolu) {
    FILE *fp;
    char ham_satir[256];
    int satir_no = 0;

    strncpy(sis->config_yolu, dosya_yolu, MAX_PATH_LEN - 1);
    sis->config_yolu[MAX_PATH_LEN - 1] = '\0';

    fp = fopen(dosya_yolu, "r");
    if (fp == NULL) {
        fprintf(stderr, "Hata: Config dosyasi acilamadi: %s\n", dosya_yolu);
        return -1;
    }

    while (fgets(ham_satir, sizeof(ham_satir), fp) != NULL) {
        char *satir;
        satir_no++;

        yorum_temizle(ham_satir);
        satir = kirp(ham_satir);
        if (*satir == '\0') {
            continue;
        }

        // 1) Tampon tanimi: A[22]
        if (strchr(satir, '[') != NULL && strchr(satir, ']') != NULL) {
            char *ac = strchr(satir, '[');
            char *kapa = strchr(satir, ']');
            char ad[MAX_NAME_LEN];
            int boyut;

            if (kapa <= ac) {
                fprintf(stderr, "Config hatasi (satir %d): %s\n", satir_no, satir);
                fclose(fp);
                return -1;
            }
            *ac = '\0';
            *kapa = '\0';
            strncpy(ad, kirp(satir), MAX_NAME_LEN - 1);
            ad[MAX_NAME_LEN - 1] = '\0';
            boyut = atoi(kirp(ac + 1));

            if (tampon_ekle(sis, ad, boyut) < 0) {
                fclose(fp);
                return -1;
            }
            continue;
        }

        // 2) Baglanti tanimi: B>C3>A, P1>A, P1>A&B, A>C1
        if (strchr(satir, '>') != NULL) {
            char *p1 = strchr(satir, '>');
            char *p2 = strchr(p1 + 1, '>');

            if (p2 != NULL) {
                // Uc parcali satir -> donusturucu: B>C3>A
                char *girdi_ad, *th_ad, *cikti_ad;
                int g_idx, c_idx, t_idx;

                *p1 = '\0';
                *p2 = '\0';
                girdi_ad = kirp(satir);
                th_ad = kirp(p1 + 1);
                cikti_ad = kirp(p2 + 1);

                g_idx = tampon_bul(sis, girdi_ad);
                c_idx = tampon_bul(sis, cikti_ad);
                if (g_idx < 0 || c_idx < 0) {
                    fprintf(stderr, "Config hatasi (satir %d): Tanimsiz tampon (%s / %s)\n",
                            satir_no, girdi_ad, cikti_ad);
                    fclose(fp);
                    return -1;
                }

                t_idx = thread_ekle(sis, th_ad, TUR_DONUSTURUCU);
                if (t_idx < 0) {
                    fclose(fp);
                    return -1;
                }
                sis->threadler[t_idx].girdi_idx = g_idx;
                sis->threadler[t_idx].cikti_idx = c_idx;
            } else {
                // Iki parcali satir -> P1>A, P1>A&B veya A>C1
                char *sol, *sag;
                int sol_tampon, sag_tampon, t_idx;

                *p1 = '\0';
                sol = kirp(satir);
                sag = kirp(p1 + 1);

                sol_tampon = tampon_bul(sis, sol);

                // Sag tarafta '&' varsa cift kilitli uretici demektir (orn: P1>A&B)
                if (strchr(sag, '&') != NULL) {
                    char *amp = strchr(sag, '&');
                    char *t1_ad, *t2_ad;
                    int idx1, idx2;

                    *amp = '\0';
                    t1_ad = kirp(sag);
                    t2_ad = kirp(amp + 1);

                    idx1 = tampon_bul(sis, t1_ad);
                    idx2 = tampon_bul(sis, t2_ad);
                    if (idx1 < 0 || idx2 < 0) {
                        fprintf(stderr, "Config hatasi (satir %d): Tanimsiz tampon (%s / %s)\n",
                                satir_no, t1_ad, t2_ad);
                        fclose(fp);
                        return -1;
                    }

                    t_idx = thread_ekle(sis, sol, TUR_URETICI);
                    if (t_idx < 0) {
                        fclose(fp);
                        return -1;
                    }
                    sis->threadler[t_idx].cikti_idx = idx1;
                    sis->threadler[t_idx].ikinci_cikti_idx = idx2;
                    sis->threadler[t_idx].cift_kilit = 1;
                } else if (sol_tampon >= 0) {
                    // Sol taraf bir tamponsa: A>C1 (tuketici)
                    t_idx = thread_ekle(sis, sag, TUR_TUKETICI);
                    if (t_idx < 0) {
                        fclose(fp);
                        return -1;
                    }
                    sis->threadler[t_idx].girdi_idx = sol_tampon;
                } else {
                    // Sag taraf tampon olmali: P1>A (uretici)
                    sag_tampon = tampon_bul(sis, sag);
                    if (sag_tampon < 0) {
                        fprintf(stderr, "Config hatasi (satir %d): Tanimsiz tampon (%s)\n",
                                satir_no, sag);
                        fclose(fp);
                        return -1;
                    }
                    t_idx = thread_ekle(sis, sol, TUR_URETICI);
                    if (t_idx < 0) {
                        fclose(fp);
                        return -1;
                    }
                    sis->threadler[t_idx].cikti_idx = sag_tampon;
                }
            }
            continue;
        }

        // 3) Sure veya aralik tanimi: t:20, P1:10, C1:10
        if (strchr(satir, ':') != NULL) {
            char *iki_nokta = strchr(satir, ':');
            char *ad;
            int deger;

            *iki_nokta = '\0';
            ad = kirp(satir);
            deger = atoi(kirp(iki_nokta + 1));

            if (strcmp(ad, "t") == 0) {
                if (deger <= 0) {
                    fprintf(stderr, "Config hatasi (satir %d): t suresi pozitif olmali.\n", satir_no);
                    fclose(fp);
                    return -1;
                }
                sis->calisma_suresi_sn = deger;
            } else {
                int t_idx = thread_bul(sis, ad);
                if (t_idx < 0) {
                    fprintf(stderr, "Uyari (satir %d): '%s' thread'i bulunamadi, satir atlandi.\n",
                            satir_no, ad);
                } else {
                    if (deger < 1) {
                        deger = 1;
                    }
                    sis->threadler[t_idx].aralik_ms = deger;
                }
            }
            continue;
        }

        fprintf(stderr, "Uyari (satir %d): Anlasilmayan satir atlandi: %s\n", satir_no, satir);
    }

    fclose(fp);

    if (sis->tampon_sayisi == 0 || sis->thread_sayisi == 0) {
        fprintf(stderr, "Hata: Config dosyasinda en az 1 tampon ve 1 thread olmali.\n");
        return -1;
    }

    return 0;
}

// ---------------- Dairesel Tampon Islemleri ----------------

// Asagidaki fonksiyonlar sadece tampon.kilit tutulurken cagrilmalidir
bool tampon_bos_mu(const Tampon *t) {
    return (t->sayi == 0);
}

bool tampon_dolu_mu(const Tampon *t) {
    return (t->sayi >= t->kapasite);
}

void tampon_ekle_icerik(Tampon *t, int deger) {
    t->veri[t->son] = deger;
    t->son = (t->son + 1) % t->kapasite;
    t->sayi++;
    t->uretilen_sayisi++;
}

int tampon_cikar_icerik(Tampon *t) {
    int deger = t->veri[t->bas];
    t->bas = (t->bas + 1) % t->kapasite;
    t->sayi--;
    t->tuketilen_sayisi++;
    return deger;
}

// ---------------- Deadlock Takip Yardimcilari ----------------

void takip_kilit_aldi(Sistem *sis, int tid, int tampon_idx) {
    pthread_mutex_lock(&sis->takip_kilit);
    sis->tutulan_kaynak[tid][tampon_idx] = 1;
    if (sis->beklenen_kaynak[tid] == tampon_idx) {
        sis->beklenen_kaynak[tid] = -1;
        sis->bekleme_baslangic_ms[tid] = 0;
        sis->bloke_uyarildi[tid] = 0;
    }
    pthread_mutex_unlock(&sis->takip_kilit);
}

void takip_kilit_birakti(Sistem *sis, int tid, int tampon_idx) {
    pthread_mutex_lock(&sis->takip_kilit);
    sis->tutulan_kaynak[tid][tampon_idx] = 0;
    pthread_mutex_unlock(&sis->takip_kilit);
}

void takip_bekleme_basla(Sistem *sis, int tid, int tampon_idx) {
    pthread_mutex_lock(&sis->takip_kilit);
    sis->beklenen_kaynak[tid] = tampon_idx;
    if (sis->bekleme_baslangic_ms[tid] == 0) {
        sis->bekleme_baslangic_ms[tid] = simdiki_zaman_ms();
    }
    pthread_mutex_unlock(&sis->takip_kilit);
}

void takip_bekleme_bitir(Sistem *sis, int tid) {
    pthread_mutex_lock(&sis->takip_kilit);
    sis->beklenen_kaynak[tid] = -1;
    sis->bekleme_baslangic_ms[tid] = 0;
    sis->bloke_uyarildi[tid] = 0;
    pthread_mutex_unlock(&sis->takip_kilit);
}

// Donusturucu thread'in hangi tampondan veri alip hangisini bekledigini gunceller
void takip_mantiksal_guncelle(Sistem *sis, int tid, int tutulan_idx, int beklenen_idx) {
    pthread_mutex_lock(&sis->takip_kilit);
    sis->mantiksal_tutulan[tid] = tutulan_idx;
    sis->mantiksal_beklenen[tid] = beklenen_idx;
    if (beklenen_idx >= 0 && sis->bekleme_baslangic_ms[tid] == 0) {
        sis->bekleme_baslangic_ms[tid] = simdiki_zaman_ms();
    } else if (beklenen_idx < 0) {
        sis->bekleme_baslangic_ms[tid] = 0;
        sis->bloke_uyarildi[tid] = 0;
    }
    pthread_mutex_unlock(&sis->takip_kilit);
}

// Izleme thread'i bu thread icin deadlock kurtarmasi istedi mi?
int takip_kurtarma_var_mi(Sistem *sis, int tid) {
    int sonuc;
    pthread_mutex_lock(&sis->takip_kilit);
    sonuc = sis->kurtarma_istegi[tid];
    sis->kurtarma_istegi[tid] = 0;
    pthread_mutex_unlock(&sis->takip_kilit);
    return sonuc;
}

// Deadlock'u yakalayabilmek ve programin donmasini onlemek icin trylock dongusu.
// Donus: 1 -> kilit alindi, 0 -> sistem durdu veya kurtarma/zaman asimi oldu.
int kaynak_kilitle_takip(Sistem *sis, IsParcacigi *th, int tampon_idx, int zaman_asimi_ms) {
    Tampon *t = &sis->tamponlar[tampon_idx];
    long bas = simdiki_zaman_ms();
    int bekliyor_yazildi = 0;

    while (sis->calisiyor) {
        if (pthread_mutex_trylock(&t->kilit) == 0) {
            long gecen = simdiki_zaman_ms() - bas;
            if (bekliyor_yazildi) {
                takip_bekleme_bitir(sis, th->id);
                th->bekleme_sayisi++;
                th->bekleme_toplam_ms += gecen;
            }
            takip_kilit_aldi(sis, th->id, tampon_idx);
            log_thread_yaz(sis, th->renk_indeksi, "%s, %s kilidini aldi", th->ad, t->ad);
            return 1;
        }

        if (!bekliyor_yazildi) {
            takip_bekleme_basla(sis, th->id, tampon_idx);
            bekliyor_yazildi = 1;
        }

        // Monitor deadlock tespit edip kurtarma istediyse veya sure dolduysa cik
        if (takip_kurtarma_var_mi(sis, th->id)) {
            long gecen = simdiki_zaman_ms() - bas;
            takip_bekleme_bitir(sis, th->id);
            th->bloke_sayisi++;
            th->bloke_toplam_ms += gecen;
            return 0;
        }

        if (zaman_asimi_ms > 0 && (simdiki_zaman_ms() - bas) >= zaman_asimi_ms) {
            long gecen = simdiki_zaman_ms() - bas;
            takip_bekleme_bitir(sis, th->id);
            th->bloke_sayisi++;
            th->bloke_toplam_ms += gecen;
            return 0;
        }

        ms_uyu(1);
    }

    if (bekliyor_yazildi) {
        takip_bekleme_bitir(sis, th->id);
    }
    return 0;
}

void kaynak_birak_takip(Sistem *sis, IsParcacigi *th, int tampon_idx) {
    Tampon *t = &sis->tamponlar[tampon_idx];
    log_thread_yaz(sis, th->renk_indeksi, "%s, %s kilidini birakti", th->ad, t->ad);
    takip_kilit_birakti(sis, th->id, tampon_idx);
    pthread_mutex_unlock(&t->kilit);
}

// ---------------- Simulasyon Ozeti / Performans Metrikleri ----------------

void metrikleri_yazdir(Sistem *sis) {
    int i;
    long toplam_uretilen = 0;
    long toplam_tuketilen = 0;
    long toplam_bekleme_sayisi = 0;
    long toplam_bekleme_ms = 0;
    long toplam_bloke_sayisi = 0;
    long toplam_bloke_ms = 0;
    double sure_sn = (double)gecen_sure_ms(sis) / 1000.0;
    double ort_bekleme = 0.0;
    double ort_bloke = 0.0;
    double toplam_verim = 0.0;
    double deadlock_sikligi = 0.0;

    if (sure_sn <= 0.001) {
        sure_sn = 0.001;
    }

    for (i = 0; i < sis->thread_sayisi; i++) {
        IsParcacigi *th = &sis->threadler[i];
        toplam_uretilen += th->uretilen;
        toplam_tuketilen += th->tuketilen;
        toplam_bekleme_sayisi += th->bekleme_sayisi;
        toplam_bekleme_ms += th->bekleme_toplam_ms;
        toplam_bloke_sayisi += th->bloke_sayisi;
        toplam_bloke_ms += th->bloke_toplam_ms;
    }

    if (toplam_bekleme_sayisi > 0) {
        ort_bekleme = (double)toplam_bekleme_ms / (double)toplam_bekleme_sayisi;
    }
    if (toplam_bloke_sayisi > 0) {
        ort_bloke = (double)toplam_bloke_ms / (double)toplam_bloke_sayisi;
    }
    toplam_verim = (double)(toplam_uretilen + toplam_tuketilen) / sure_sn;
    deadlock_sikligi = (double)sis->deadlock_sayisi / sure_sn;

    pthread_mutex_lock(&sis->log_kilit);

    printf("\n----------------------------------------\n");
    printf("SIMULASYON OZETI:\n");
    printf("Config dosyasi              : %s\n", sis->config_yolu);
    printf("Toplam gecen sure           : %.2f saniye\n", sure_sn);
    printf("Toplam uretilen oge         : %ld\n", toplam_uretilen);
    printf("Toplam tuketilen oge        : %ld\n", toplam_tuketilen);
    printf("Verim (Throughput)          : %.2f islem/sn\n", toplam_verim);
    printf("  Uretim verimi             : %.2f oge/sn\n", (double)toplam_uretilen / sure_sn);
    printf("  Tuketim verimi            : %.2f oge/sn\n", (double)toplam_tuketilen / sure_sn);
    printf("Ortalama bekleme suresi     : %.2f ms (olay: %ld)\n", ort_bekleme, toplam_bekleme_sayisi);
    printf("Toplam bloke olma suresi    : %ld ms (olay: %ld)\n", toplam_bloke_ms, toplam_bloke_sayisi);
    printf("Ortalama bloke olma suresi  : %.2f ms\n", ort_bloke);
    printf("Tespit edilen deadlock      : %ld (mutex: %ld, dongusel tampon: %ld)\n",
           sis->deadlock_sayisi,
           sis->deadlock_sayisi - sis->mantiksal_deadlock,
           sis->mantiksal_deadlock);
    printf("Deadlock sikligi            : %.3f /sn (%.2f /dk)\n",
           deadlock_sikligi, deadlock_sikligi * 60.0);
    printf("Deadlock kurtarma sayisi    : %ld\n", sis->kurtarma_sayisi);
    printf("Uzun sureli bloke uyarisi   : %ld\n", sis->uzun_bloke_sayisi);
    printf("----------------------------------------\n");
    for (i = 0; i < sis->tampon_sayisi; i++) {
        Tampon *t = &sis->tamponlar[i];
        printf("Tampon %-3s (boyut=%d) -> uretilen=%ld, tuketilen=%ld, kalan=%d\n",
               t->ad, t->kapasite, t->uretilen_sayisi, t->tuketilen_sayisi, t->sayi);
    }
    printf("----------------------------------------\n\n");

    if (sis->log_dosya != NULL) {
        fprintf(sis->log_dosya, "\n----------------------------------------\n");
        fprintf(sis->log_dosya, "SIMULASYON OZETI:\n");
        fprintf(sis->log_dosya, "Config dosyasi              : %s\n", sis->config_yolu);
        fprintf(sis->log_dosya, "Toplam gecen sure           : %.2f saniye\n", sure_sn);
        fprintf(sis->log_dosya, "Toplam uretilen oge         : %ld\n", toplam_uretilen);
        fprintf(sis->log_dosya, "Toplam tuketilen oge        : %ld\n", toplam_tuketilen);
        fprintf(sis->log_dosya, "Verim (Throughput)          : %.2f islem/sn\n", toplam_verim);
        fprintf(sis->log_dosya, "  Uretim verimi             : %.2f oge/sn\n", (double)toplam_uretilen / sure_sn);
        fprintf(sis->log_dosya, "  Tuketim verimi            : %.2f oge/sn\n", (double)toplam_tuketilen / sure_sn);
        fprintf(sis->log_dosya, "Ortalama bekleme suresi     : %.2f ms (olay: %ld)\n",
                ort_bekleme, toplam_bekleme_sayisi);
        fprintf(sis->log_dosya, "Toplam bloke olma suresi    : %ld ms (olay: %ld)\n",
                toplam_bloke_ms, toplam_bloke_sayisi);
        fprintf(sis->log_dosya, "Ortalama bloke olma suresi  : %.2f ms\n", ort_bloke);
        fprintf(sis->log_dosya, "Tespit edilen deadlock      : %ld (mutex: %ld, dongusel tampon: %ld)\n",
                sis->deadlock_sayisi,
                sis->deadlock_sayisi - sis->mantiksal_deadlock,
                sis->mantiksal_deadlock);
        fprintf(sis->log_dosya, "Deadlock sikligi            : %.3f /sn (%.2f /dk)\n",
                deadlock_sikligi, deadlock_sikligi * 60.0);
        fprintf(sis->log_dosya, "Deadlock kurtarma sayisi    : %ld\n", sis->kurtarma_sayisi);
        fprintf(sis->log_dosya, "Uzun sureli bloke uyarisi   : %ld\n", sis->uzun_bloke_sayisi);
        fprintf(sis->log_dosya, "----------------------------------------\n");
        for (i = 0; i < sis->tampon_sayisi; i++) {
            Tampon *t = &sis->tamponlar[i];
            fprintf(sis->log_dosya, "Tampon %-3s (boyut=%d) -> uretilen=%ld, tuketilen=%ld, kalan=%d\n",
                    t->ad, t->kapasite, t->uretilen_sayisi, t->tuketilen_sayisi, t->sayi);
        }
        fprintf(sis->log_dosya, "----------------------------------------\n\n");
    }

    pthread_mutex_unlock(&sis->log_kilit);
}
