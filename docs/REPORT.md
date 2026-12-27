# SAKARYA ÜNİVERSİTESİ
## BİLGİSAYAR VE BİLİŞİM BİLİMLERİ FAKÜLTESİ
## BİLGİSAYAR MÜHENDİSLİĞİ BÖLÜMÜ

### 2026–2027 GÜZ DÖNEMİ İŞLETİM SİSTEMLERİ DERSİ PROJE RAPORU

**Proje Konusu:** Çoklu İş Parçacıklı Üretici–Tüketici ve Kilitlenme (Deadlock) Tespit Sistemi

- G221210594 / Zaina Al dous
- G231210564 / Entesar Kadan
- G231210551 / Ahmad Alturuk

**Teslim Tarihi:** 27.12.2026

---

## 1. Giriş

Bu projede, işletim sistemleri dersinde işlenen çoklu iş parçacığı (multithreading), üretici–tüketici problemi, senkronizasyon ve kilitlenme (deadlock) konularını C dilinde tek bir uygulamada birleştirdik. Amaç, sınırlı boyutlu paylaşılan tamponlar üzerinde birden fazla üretici ve tüketici iş parçacığını eşzamanlı çalıştırmak, oluşabilecek kilitlenmeleri ayrı bir izleme iş parçacığıyla tespit etmek ve beş farklı iş yükü altında performansı ölçmektir.

Üretici–tüketici modeli, görev kuyrukları ve veri hatları gibi gerçek sistemlerin temelidir. Tampon boyutu sınırlı olduğundan üreticilerin dolu tamponda, tüketicilerin ise boş tamponda beklemesi gerekir. Doğru senkronizasyon olmazsa yarış durumu (race condition) oluşur ve sayaçlar ya da veri bütünlüğü bozulur. Projede hem tüketip hem üreten dönüştürücü iş parçacıkları da desteklendiği için birden fazla tampon arasında oluşabilecek döngüsel beklemeler ayrıca izlenmiştir.

---

## 2. Tasarım Yaklaşımı

Uygulamayı okunabilir tutmak için modüler bir yapı kurduk ve dinamik bellek tahsisi (malloc) kullanmadan sabit boyutlu dizilerle çalıştık.

### 2.1. Dosya ve Modül Yapısı

| Dosya / Klasör | Görevi |
| --- | --- |
| Makefile | Projenin Linux/POSIX ortamında derlenmesini ve temizlenmesini sağlar. |
| configs/ | 5 deneyin yapılandırma dosyalarını (deney1–deney5) içerir. |
| common/utils.h, utils.c | Veri yapıları, yapılandırma ayrıştırıcı, dairesel tampon, loglama, kilit takibi ve özet metrik çıktısı. |
| src/main.c | Yapılandırmayı okur, iş parçacıklarını başlatır, süre sonunda kapatıp özeti yazdırır. |
| src/producer.c | Normal üretici ve Deney 3 için çift kilitli üretici iş parçacıkları. |
| src/consumer.c | Standart tüketici ve dönüştürücü (hem tüketip hem üreten) iş parçacıkları. |
| src/deadlock.c | Bekleme Grafiği (Wait-for Graph) ve bloke kontrolü yapan izleme modülü. |
| docs/ | Teknik raporun bulunduğu klasör. |

### 2.2. Genel Akış ve Yapılandırma Ayrıştırıcı

Program açıldığında önce sistem yapıları ve kilitler hazırlanır. Komut satırından verilen yapılandırma dosyası satır satır okunur; yorumlar ve boşluklar temizlenerek tampon boyutları (`A[6]`), toplam çalışma süresi (`t:60`), bağlantılar (`P1>A`, `A>C1`, `B>C3>A`), Deney 3 için çift kilitli üreticiler (`P1>A&B`) ve milisaniye cinsinden işlem aralıkları (`P1:10`) tanımlanır. Ardından log dosyası açılır, önce izleme iş parçacığı sonra tüm işçi iş parçacıkları başlatılır. Süre dolduğunda veya Ctrl+C geldiğinde çalışma bayrağı kapatılır, bekleyen iş parçacıkları uyandırılır, hepsinin bitmesi beklenir ve özet metrikler yazdırılır.

### 2.3. Dairesel Tampon ve Dönüştürücü Akışı

Her tampon sabit boyutlu bir tamsayı dizisi üzerinde dairesel kuyruk olarak çalışır; baş ve son indeksleri kapasiteye göre başa döndüğünden veri kaydırma yapılmaz. Anlık eleman sayısı, toplam üretilen ve tüketilen sayıları ayrı tutulur.

Dönüştürücü iş parçacığı her döngüsünde önce girdi tamponundan veri alır (boşsa bekler) ve girdi kilidini bırakır; ardından hangi tampondan alıp hangisine yazmayı beklediğini izleme tablosuna kaydedip çıktı tamponuna yazar (doluysa bekler) ve işlem sonunda kaydı temizler.

---

## 3. Senkronizasyon Tasarımı

Yarış durumunu önlemek için POSIX karşılıklı dışlama kilitleri (mutex) ve koşul değişkenleri (condition variable) birlikte kullanıldı. Tek bir genel kilit yerine kaynak bazlı ayrı kilitler tercih edildi:

| Mekanizma | Koruduğu Kaynak | Amacı |
| --- | --- | --- |
| Tampon kilidi (her tampon için ayrı) | Dairesel dizi, indeksler, eleman sayısı | Eşzamanlı güncellemeden doğan yarış durumunu önler. |
| Dolu değil / Boş değil koşul değişkenleri | Tampon doluluk ve boşluk durumu | Tampon doluyken üreticiyi, boşken tüketiciyi bekletir. |
| Log kilidi | Terminal ve log dosyası | Log satırlarının birbirine karışmasını engeller. |
| Takip kilidi | İzleme matrisi ve kurtarma bayrakları | İşçiler ile izleme modülü arasındaki ortak veriyi korur. |
| Sayaç kilidi | Sıralı öğe değeri | Üretilen her öğeye benzersiz tamsayı değeri verir. |

Üretici dolu tamponda, tüketici boş tamponda 200 ms zaman aşımlı koşul beklemesi yapar; bekleme sırasında kilit işletim sistemi tarafından bırakılır ve koşul döngü içinde yeniden kontrol edilir. Süre sonunda ana iş parçacığı her tampon için dolu-değil ve boş-değil koşul değişkenlerinde toplu uyandırma (broadcast) göndererek tüm iş parçacıklarını takılmadan kapatır.

Kilit alma işlemleri kısa aralıklı deneme (`trylock`) döngüsüyle yürütülür; bu sayede beklenen kaynak bilgisi izleme tablosuna yazılır ve kurtarma istendiğinde iş parçacığı kilitten çıkabilir. Tüm olaylar monotonik saatle milisaniye damgalı olarak terminalde renkli (kilitlenme kırmızı, bloke sarı), log dosyasında ise düz metin biçiminde kaydedilir.

---

## 4. Kilitlenme (Deadlock) Tespit Yöntemi

Ayrı bir izleme (monitor) iş parçacığı her 100 ms'de bir üç kontrol yapar:

1. **Bekleme Grafiği (Wait-for Graph) ve DFS:** Takip kilidi altında tutulan kaynak matrisi ve beklenen kaynak dizisinin anlık kopyası alınır. Bir iş parçacığı `r` kilidini beklerken başka bir iş parçacığı `r` kilidini tutuyorsa bekleyenden tutana yönlü kenar çizilir. Derinlik öncelikli arama (DFS) ile aktif aramadaki bir düğüme geri dönülürse döngüsel bekleme tespit edilir, zincir loglanır ve döngüdeki bir iş parçacığına kurtarma sinyali gönderilir.
2. **Döngüsel Tampon Kontrolü:** Dönüştürücülerde bir iş parçacığı A'dan alıp dolu B'yi beklerken başka biri B'den alıp dolu A'yı bekliyorsa bu durum döngüsel tampon kilitlenmesi olarak raporlanır. Doluluk `trylock` ile kontrol edilir ve aynı olayın her 100 ms'de tekrar sayılmaması için 500 ms soğuma süresi uygulanır.
3. **Uzun Süreli Bloke Uyarısı:** Herhangi bir kaynakta 1000 ms'den uzun bekleyen iş parçacıkları için tek seferlik bloke uyarısı yazılır.

**Deney 3'teki yapay kilitlenme:** 4 üretici ikiye ayrıldı; P1 ve P2 önce A sonra B kilidini (arada 5 ms bekleyerek), P3 ve P4 ise önce B sonra A kilidini alır. Karşılıklı kilit çakışması oluştuğunda izleme modülü döngüyü yakalar; kurtarma sinyali veya 150 ms zaman aşımıyla ilgili üretici ilk kilidini bırakıp yeniden dener. Böylece program donmadan kilitlenme sayısı ve sıklığı ölçülebilir.

---

## 5. Deneyler

Beş deneyin tamamı Linux/WSL ortamında derlenip yaklaşık 60 saniye çalıştırılmış ve `logs/deney1.log`–`logs/deney5.log` dosyalarına kaydedilmiştir.

### 5.1. Deney Yapılandırmaları

| Deney | Senaryo | Üreticiler | Tüketiciler | Tamponlar | Süre | Not |
| --- | --- | --- | --- | --- | --- | --- |
| Deney 1 | Düşük yük | 2 (10 ms) | 2 (10 ms) | A[6] | 60 sn | Dengeli hafif yük |
| Deney 2 | Yüksek yük | 10 (10 ms) | 10 (10 ms) | A[20] | 60 sn | Yüksek eşzamanlılık |
| Deney 3 | Kilitlenme | 4 (10 ms) | 5 (10 ms) | A[5], B[5] | 60 sn | P1,P2: A→B; P3,P4: B→A; C5 dönüştürücü (B→A) |
| Deney 4 | Darboğaz | 4 (50 ms) | 10 (10 ms) | A[5] | 60 sn | Yavaş üretim, hızlı tüketim |
| Deney 5 | Döngüsel bağımlılık | 2 (100 ms, A) | 10 (10 ms) | A[5], B[5] | 60 sn | 2 A→B, 6 B→A dönüştürücü; 2 sadece A |

### 5.2. Gerçek Deney Sonuçları ve Gözlemler

- **Deney 1 (Düşük Yük – 60.05 sn):** 11458 üretilen, 11455 tüketilen (A kalan: 3); verim **381.59 işlem/sn**. Ortalama bekleme 1.80 ms (542 olay), toplam bloke 2 ms (6 olay, ort. 0.33 ms). Deadlock ve bloke uyarısı yok. Dengeli hızlarda sistem sorunsuz çalıştı.
- **Deney 2 (Yüksek Yük – 60.03 sn):** 54119 üretilen, 54106 tüketilen (A kalan: 13); verim **1802.73 işlem/sn**. Bekleme olayı 32115'e çıksa da ortalama bekleme 2.34 ms, toplam bloke 654 ms (566 olay, ort. 1.16 ms) kaldı. Deadlock ve bloke uyarısı oluşmadı.
- **Deney 3 (Kilitlenme – 60.15 sn):** 993 üretilen, 993 tüketilen (A: 518/518 kalan 0; B: 475/475 kalan 0); verim **33.02 işlem/sn**. Ortalama bekleme 117.03 ms (3105 olay), toplam bloke 172553 ms (1439 olay, ort. 119.91 ms). Zıt kilit sırasıyla **593 gerçek mutex deadlock** (591.52 /dk; örn. P1→P3→P1 ve P2→P3→P2), **810 kurtarma** (150 ms zaman aşımı denemeleri dahil) ve 1 uzun bloke uyarısı kaydedildi; program donmadan tamamlandı.
- **Deney 4 (Darboğaz – 60.16 sn):** 4732 üretilen, 4731 tüketilen (A kalan: 1); verim **157.29 işlem/sn** (üretim: 78.65 öğe/sn). Yavaş üreticiler yüzünden hızlı tüketiciler boş tamponda toplam **120293 ms** bloke oldu (2597 olay, ort. 46.32 ms; ort. bekleme 40.59 ms). Loglarda görülen 246 mutex uyarısı (`C1(bekliyor:A) -> C2(bekliyor:A) -> C1`), koşul beklemesi sırasında takip tablosunda tutulan kaynak kaydının temizlenmemesinden doğan **yanlış pozitif** kayıtlardır (kurtarma: 0).
- **Deney 5 (Döngüsel Bağımlılık – 60.18 sn):** 384 üretilen, 374 tüketilen (A: 238/233 kalan 5; B: 146/141 kalan 5); verim **12.60 işlem/sn**. Ortalama bekleme 746.33 ms (372 olay), toplam bloke 272967 ms (329 olay, ort. 829.69 ms), 16 uzun bloke uyarısı. Son üretim **7367 ms** anında gerçekleşmiş, iki tampon da 5/5 dolunca **7385 ms–59676 ms** arasında toplam **105 gerçek döngüsel tampon deadlock** (`C1(A->B) <-> C3(B->A)`) raporlanmıştır. Ayrıca Deney 4'teki aynı sebeple 573 yanlış pozitif mutex uyarısı (kurtarma: 0) yazılmıştır.

---

## 6. Performans Değerlendirmesi

### 6.1. Karşılaştırmalı Tablo

| Metrik | Deney 1 | Deney 2 | Deney 3 | Deney 4 | Deney 5 |
| --- | --- | --- | --- | --- | --- |
| Geçen Süre (sn) | 60.05 | 60.03 | 60.15 | 60.16 | 60.18 |
| Üretilen / Tüketilen Öğe | 11458 / 11455 | 54119 / 54106 | 993 / 993 | 4732 / 4731 | 384 / 374 |
| Verim (işlem/sn) | 381.59 | 1802.73 | 33.02 | 157.29 | 12.60 |
| Üretim / Tüketim Verimi (öğe/sn) | 190.82 / 190.77 | 901.47 / 901.26 | 16.51 / 16.51 | 78.65 / 78.64 | 6.38 / 6.21 |
| Ort. Bekleme (ms) | 1.80 | 2.34 | 117.03 | 40.59 | 746.33 |
| Toplam Bloke (ms) | 2 | 654 | 172553 | 120293 | 272967 |
| Ort. Bloke (ms) | 0.33 | 1.16 | 119.91 | 46.32 | 829.69 |
| Tespit Edilen Deadlock | 0 | 0 | 593 (mutex) | 246* | 678 (105 döng., 573*) |
| Deadlock Sıklığı (/dk) | 0.00 | 0.00 | 591.52 | 245.33* | 675.98 |
| Kurtarma / Uzun Bloke | 0 / 0 | 0 / 0 | 810 / 1 | 0 / 0 | 0 / 16 |

*(\* Koşul beklemesi sırasında takip tablosunda tutulan kaynak kaydının temizlenmemesinden kaynaklanan yanlış pozitif mutex uyarıları.)*

### 6.2. Yorum

- **Yük artışı (Deney 1 → 2):** İş parçacığı sayısı 5 kat arttığında verim ~4.72 kat yükseldi (381.59 → 1802.73 işlem/sn). Tamponun A[20] yapılması blokeyi düşük tuttu; tek kilit üzerindeki çekişme bekleme sayısını artırsa da ortalama süre 2.34 ms seviyesinde kaldı.
- **Zıt kilit sırası (Deney 3):** Sadece 9 iş parçacığı olmasına rağmen kilit çakışmaları verimi 33.02 işlem/sn'ye düşürdü ve ortalama bloke süresini 119.91 ms'ye çıkardı.
- **Darboğaz (Deney 4):** 4 üretici her 50 ms'de ürettiğinden teorik sınır ~80 öğe/sn'dir; ölçülen 78.65 öğe/sn bu sınıra çok yakındır. Artan tüketici sayısı verimi yükseltemeyip sadece boş tamponda bekleme süresini (120293 ms) büyüttü.
- **Döngüsel bağımlılık (Deney 5):** Tamponlar 7.37. saniyede tamamen dolduğu için kalan ~52.8 saniyede akış durdu; bu da en düşük verimi (12.60 işlem/sn) ve en yüksek bloke süresini (ort. 829.69 ms) doğurdu.
- **Veri tutarlılığı:** Tüm deneylerde `üretilen - tüketilen = kalan` eşitliği tam olarak sağlandı (3, 13, 0+0, 1, 5+5); yarış durumu veya veri kaybı yaşanmadı.

---

## 7. Sonuç

POSIX iş parçacıklarıyla yapılandırma tabanlı, renkli terminal ve dosya loglamalı bir üretici–tüketici ve kilitlenme tespit sistemi geliştirip beş deneyi 60 saniye boyunca çalıştırdık. Dengeli yüklerde (Deney 1–2) yüksek verim ve sıfır kilitlenme elde edildi; darboğazda (Deney 4) yavaş üretim tüm sistemi sınırladı; zıt kilit sırası (Deney 3) 593 gerçek mutex kilitlenmesi oluşturdu ve kurtarma mekanizması donmayı önledi; döngüsel bağımlılık (Deney 5) ise iki tampon dolunca sistemi ~7.4. saniyede durdurdu.

Karşılaştığımız başlıca zorluklar, süre sonunda bekleyen iş parçacıklarını takılmadan kapatmak (zaman aşımlı bekleme ve toplu uyandırma ile çözüldü) ve koşul beklemesinde takip tablosunun yanlış pozitif mutex uyarısı üretmesiydi (Deney 4 ve Deney 5). Koşul beklemesine girerken tutulan kaynak işaretinin geçici olarak sıfırlanıp uyanınca geri alınması bu yanlış uyarıları tamamen giderecek bir iyileştirme olarak not edilmiştir.

---

## 8. Kaynaklar

1. Silberschatz, Galvin, Gagne – *Operating System Concepts*
2. Tanenbaum – *Modern Operating Systems*
3. POSIX Threads (pthreads) Kılavuz Sayfaları
4. Sakarya Üniversitesi İşletim Sistemleri Dersi Proje Yönergesi

## 9. GitHub Bağlantısı

- [GITHUB DEPO LİNKİ EKLENECEK]
