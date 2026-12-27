# Çoklu İş Parçacıklı Üretici-Tüketici ve Kilitlenme (Deadlock) Tespit Sistemi

Sakarya Üniversitesi Bilgisayar Mühendisliği Bölümü  
**2026–2027 Güz Dönemi – İşletim Sistemleri Dersi Projesi**

## Grup Üyeleri
- Zaina Al dous – G221210594
- Entesar Kadan – G231210564
- Ahmad Alturuk – G231210551

## Proje Özeti
Bu proje, C dilinde POSIX iş parçacıkları (`pthread`) kullanılarak geliştirilmiş çoklu iş parçacıklı bir **Üretici–Tüketici (Producer–Consumer)** ve **Kilitlenme (Deadlock) Tespit** sistemidir.

- Sınırlı tamponlar (bounded buffer) **dairesel dizi** mantığıyla çalışır.
- Karşılıklı dışlama ve senkronizasyon `pthread_mutex_t` ve `pthread_cond_t` ile sağlanır.
- Hem tüketip hem üreten (`B>C3>A`) dönüştürücü iş parçacıkları desteklenir.
- Ayrı bir izleme (monitor) iş parçacığı **Bekleme Grafiği (Wait-for Graph)** ve DFS döngü kontrolü kullanarak kilitlenmeleri ve uzun süreli bloke olmaları tespit eder.
- Loglama işlemleri ayrı bir `log_kilit` mutex'i ile korunur; terminalde her iş parçacığı kendi ANSI rengiyle (deadlock uyarıları kalın kırmızı, bloke uyarıları sarı) yazdırılır ve `logs/<deney>.log` dosyasına temiz düz metin olarak kaydedilir.
- Program `t` saniye dolduğunda düzgün şekilde kapanır ve geçen seneki proje yapısına benzer sade bir `SIMULASYON OZETI` kutusuyla performans metriklerini ekrana ve log dosyasına yazar.

## Dizin Yapısı
```text
G231210564/
├── Makefile
├── README.md
├── configs/
│   ├── deney1.cfg      (Düşük yük)
│   ├── deney2.cfg      (Yüksek yük)
│   ├── deney3.cfg      (Kilitlenme / Deadlock)
│   ├── deney4.cfg      (Darboğaz)
│   └── deney5.cfg      (Döngüsel Bağımlılık)
├── src/
│   ├── main.c          (Giriş noktası, thread yönetimi ve metrik özeti)
│   ├── producer.c      (Üretici ve çift kilitli üretici thread fonksiyonları)
│   ├── consumer.c      (Tüketici ve dönüştürücü thread fonksiyonları)
│   └── deadlock.c      (Bekleme grafiği ve kilitlenme tespit modülü)
├── common/
│   ├── utils.c         (Tampon, config parser, loglama, zaman ölçüm ve kilit takibi)
│   └── utils.h         (Struct tanımları, sabitler ve prototipler)
└── docs/
    └── (Teknik rapor PDF dosyası buraya eklenecektir)
```

## Derleme ve Çalıştırma (Linux / WSL / POSIX)
Derlemek için:
```bash
make
```

Çalıştırmak için:
```bash
./app configs/deney1.cfg
./app configs/deney2.cfg
./app configs/deney3.cfg
./app configs/deney4.cfg
./app configs/deney5.cfg
```

Kısa süreli deneme yapmak için ilgili `.cfg` dosyasındaki `t:60` satırını örneğin `t:5` olarak değiştirebilirsiniz.

Derlenen dosyaları ve logları temizlemek için:
```bash
make clean
```

## Yapılandırma Dosyası Formatı
```text
A[22]          // A tamponunun boyutu
B[12]          // B tamponunun boyutu
t:20           // çalışma süresi (saniye)
P1>A           // P1 üreticisi A tamponuna üretir
P1>A&B         // Çift kilitli üretici (önce A, sonra B kilidini alır - Deney 3 için)
A>C1           // C1 tüketicisi A tamponundan tüketir
B>C3>A         // C3 tüketicisi B'den tüketip A'ya üretir
P1:10          // P1 her 10 ms'de bir üretir
C1:10          // C1 her 10 ms'de bir tüketir
```

## Deneyler (Her Biri 60 Saniye)
1. **deney1.cfg (Düşük yük):** 2 üretici (10 ms), 2 tüketici (10 ms), `A[6]`
2. **deney2.cfg (Yüksek yük):** 10 üretici (10 ms), 10 tüketici (10 ms), `A[20]`
3. **deney3.cfg (Kilitlenme):** 4 üretici (10 ms, `P1,P2: A&B`, `P3,P4: B&A` zıt kilit sırası), 5 tüketici (10 ms), `A[5]`, `B[5]`
4. **deney4.cfg (Darboğaz):** 4 üretici (50 ms), 10 tüketici (10 ms), `A[5]`
5. **deney5.cfg (Döngüsel Bağımlılık):** 2 üretici (100 ms, `A`), 10 tüketici (10 ms: 2 `A->B`, 6 `B->A`, 2 `A`), `A[5]`, `B[5]`

## Ölçülen Metrikler
- Verim (*Throughput* – saniyede yapılan toplam işlem, üretim ve tüketim verimi)
- Ortalama bekleme süresi (ms)
- Toplam ve ortalama bloke olma süresi (ms)
- Tespit edilen kilitlenme (*deadlock*) sayısı (mutex ve döngüsel tampon) ve sıklığı
- Deadlock kurtarma sayısı ve uzun süreli bloke uyarı sayısı

## Not: Deadlock Tespiti ve Kurtarma
Deney 3'te `P1, P2` thread'leri önce `A` sonra `B` kilidini alırken `P3, P4` thread'leri önce `B` sonra `A` kilidini alır. Bu zıt sıralama karşılıklı kilitlenmeye yol açar. Program sonsuza kadar donmasın diye kilit alma işlemleri `pthread_mutex_trylock` ve zaman aşımı/kurtarma mekanizmasıyla izlenir:
- Monitor thread'i **Wait-for Graph** üzerinde DFS ile döngüyü yakalar, loglar ve döngüdeki bir thread'e kurtarma sinyali gönderir.
- İlgili thread ilk kilidini bırakıp kısa bir beklemeden sonra yeniden dener; böylece sistem `t` saniye sonunda düzgün kapanıp tüm metrikleri raporlar.
