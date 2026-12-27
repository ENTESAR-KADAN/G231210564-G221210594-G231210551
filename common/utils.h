#ifndef UTILS_H
#define UTILS_H

#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <time.h>

// Sabit sinirlar (dinamik bellek kullanmadan statik dizilerle calisiyoruz)
#define MAX_BUFFERS     10
#define MAX_THREADS     64
#define MAX_NAME_LEN    16
#define MAX_BUFFER_CAP  256
#define MAX_PATH_LEN    256

// Deadlock izleme ayarlari
#define MONITOR_ARALIK_MS    100   // Izleme thread'i her 100 ms'de bir kontrol eder
#define DEADLOCK_ESIK_MS     150   // Kilit bu surede alinamazsa kurtarma denenir
#define BLOKE_UYARI_ESIK_MS  1000  // 1 sn ustu beklemeler uzun bloke sayilir

// Is parcacigi (thread) turleri
typedef enum {
    TUR_URETICI = 0,       // P1>A veya P1>A&B
    TUR_TUKETICI,          // A>C1
    TUR_DONUSTURUCU        // B>C3>A (hem tuketir hem uretir)
} ThreadTuru;

// Paylasilan sinirli tampon (dairesel dizi / circular buffer)
typedef struct {
    char ad[MAX_NAME_LEN];         // Tampon adi (A, B gibi)
    int veri[MAX_BUFFER_CAP];      // Tampon elemanlari
    int kapasite;                  // Maksimum eleman sayisi
    int bas;                       // Okuma indeksi (front)
    int son;                       // Yazma indeksi (rear)
    int sayi;                      // Anlik eleman sayisi (count)

    pthread_mutex_t kilit;         // Kritik bolge kilidi
    pthread_cond_t dolu_degil;     // Ureticilerin yer acilmasini bekledigi kosul
    pthread_cond_t bos_degil;      // Tuketicilerin veri gelmesini bekledigi kosul

    long uretilen_sayisi;          // Bu tampona eklenen toplam oge
    long tuketilen_sayisi;         // Bu tampondan alinan toplam oge
} Tampon;

// Bir is parcaciginin yapilandirma ve calisma bilgileri
typedef struct {
    int id;                        // 0..thread_sayisi-1 arasi sira no
    char ad[MAX_NAME_LEN];         // P1, C1, C3 gibi
    ThreadTuru tur;
    int renk_indeksi;              // Terminalde ANSI renk secimi icin

    int girdi_idx;                 // Okudugu tampon indeksi (-1 ise yok)
    int cikti_idx;                 // Yazdigi tampon indeksi (-1 ise yok)
    int ikinci_cikti_idx;          // Cift kilitli ureticide 2. tampon (-1 ise yok)
    int cift_kilit;                // 1 ise once cikti_idx, sonra ikinci_cikti_idx kilitlenir

    int aralik_ms;                 // Her islem arasi bekleme suresi (ms)
    pthread_t tid;                 // POSIX thread tanimlayicisi

    // Her thread'in kendi istatistikleri
    long uretilen;
    long tuketilen;
    long bekleme_sayisi;
    long bekleme_toplam_ms;
    long bloke_sayisi;
    long bloke_toplam_ms;
    long deadlock_kurtarma;
} IsParcacigi;

// Tum sistemin paylastigi genel durum yapisi
typedef struct {
    Tampon tamponlar[MAX_BUFFERS];
    int tampon_sayisi;

    IsParcacigi threadler[MAX_THREADS];
    int thread_sayisi;

    int calisma_suresi_sn;         // Config'teki t degeri (saniye)
    volatile int calisiyor;        // 1: devam et, 0: dur
    long baslangic_ms;             // Simulasyonun basladigi zaman (ms)

    // Loglama icin ayri kilit (ciktilar birbirine karismasin)
    pthread_mutex_t log_kilit;
    FILE *log_dosya;

    // Deadlock takip tablosu (Bekleme Grafigi / Wait-for Graph icin)
    pthread_mutex_t takip_kilit;
    int tutulan_kaynak[MAX_THREADS][MAX_BUFFERS];  // thread i, tampon r kilidini tutuyor mu?
    int beklenen_kaynak[MAX_THREADS];              // thread i hangi tampon kilidini bekliyor? (-1: yok)
    int mantiksal_tutulan[MAX_THREADS];            // donusturucu hangi tampondan veri aldi? (-1: yok)
    int mantiksal_beklenen[MAX_THREADS];           // donusturucu hangi tampona yazmayi bekliyor? (-1: yok)
    long bekleme_baslangic_ms[MAX_THREADS];        // ne zamandan beri bekliyor? (0: beklemiyor)
    int bloke_uyarildi[MAX_THREADS];               // ayni blokeyi tekrar tekrar yazmamak icin
    int kurtarma_istegi[MAX_THREADS];              // deadlock tespitinde kurtarma sinyali

    // Deadlock metrikleri
    long deadlock_sayisi;          // Tespit edilen toplam deadlock sayisi
    long mantiksal_deadlock;       // Tampon kaynakli dongusel bekleme sayisi
    long kurtarma_sayisi;          // Toplam kilit birakip yeniden deneme sayisi
    long uzun_bloke_sayisi;        // Esik suresini asan bloke sayisi

    // Uretilen degerler icin benzersiz sayac
    pthread_mutex_t sayac_kilit;
    int sonraki_deger;

    // Deadlock izleme thread'i
    pthread_t monitor_tid;
    int monitor_aktif;

    // Config dosya yolu
    char config_yolu[MAX_PATH_LEN];
} Sistem;

// Thread fonksiyonlarina gecilen arguman
typedef struct {
    Sistem *sis;
    int thread_idx;
} ThreadArg;

// --- Zaman ve uyku yardimcilari ---
long simdiki_zaman_ms(void);
long gecen_sure_ms(const Sistem *sis);
void ms_uyu(int ms);
void mutlak_zaman_ekle_ms(struct timespec *ts, int ek_ms);

// --- Loglama (ANSI renkli terminal + duz metin log dosyasi) ---
int log_ac(Sistem *sis, const char *config_yolu);
void log_kapat(Sistem *sis);
void log_yaz(Sistem *sis, const char *format, ...);
void log_thread_yaz(Sistem *sis, int renk_idx, const char *format, ...);
void log_renkli_yaz(Sistem *sis, const char *renk_kodu, const char *format, ...);

// --- Config ayristirma ---
int tampon_bul(const Sistem *sis, const char *ad);
int thread_bul(const Sistem *sis, const char *ad);
int config_yukle(Sistem *sis, const char *dosya_yolu);

// --- Sistem yonetimi ---
void sistem_baslat(Sistem *sis);
void sistem_temizle(Sistem *sis);
int sonraki_oge_degeri(Sistem *sis);

// --- Yardimci tampon fonksiyonlari (queue_is_empty/full mantigi) ---
void tampon_baslat(Tampon *t, const char *ad, int kapasite);
bool tampon_bos_mu(const Tampon *t);
bool tampon_dolu_mu(const Tampon *t);
void tampon_ekle_icerik(Tampon *t, int deger);
int tampon_cikar_icerik(Tampon *t);

// --- Kilit takip yardimcilari (deadlock.c ile ortak kullanilir) ---
void takip_kilit_aldi(Sistem *sis, int tid, int tampon_idx);
void takip_kilit_birakti(Sistem *sis, int tid, int tampon_idx);
void takip_bekleme_basla(Sistem *sis, int tid, int tampon_idx);
void takip_bekleme_bitir(Sistem *sis, int tid);
void takip_mantiksal_guncelle(Sistem *sis, int tid, int tutulan_idx, int beklenen_idx);
int takip_kurtarma_var_mi(Sistem *sis, int tid);

// Guvenli ve deadlock takip destekli kilit alma / birakma
int kaynak_kilitle_takip(Sistem *sis, IsParcacigi *th, int tampon_idx, int zaman_asimi_ms);
void kaynak_birak_takip(Sistem *sis, IsParcacigi *th, int tampon_idx);

// --- Diger modullerin thread fonksiyonlari ---
void *uretici_thread(void *arg);
void *tuketici_thread(void *arg);
void *donusturucu_thread(void *arg);
void *deadlock_monitor_thread(void *arg);

// --- Ozet metrik yazdirma ---
void metrikleri_yazdir(Sistem *sis);

#endif // UTILS_H
