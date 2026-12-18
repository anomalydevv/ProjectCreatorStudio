# Proje Oluşturucu

Windows üzerinde proje klasörlerini tek yerden yönetmeyi, yeni proje klasörleri oluşturmayı ve bunları tek tıkla Visual Studio Code ile açmayı sağlayan raylib tabanlı bir C masaüstü uygulaması.

> Depo: [anomalydevv/ProjectCreatorStudio](https://github.com/anomalydevv/ProjectCreatorStudio) · Uygulama içi başlık: **Proje Oluşturucu**

## Özellikler

- **Proje Dizini Ekle** butonu ile Windows'un yerel klasör seçicisini (`IFileOpenDialog`) açar.
- Seçilen klasörü, kendi adıyla ana menüdeki **Dizinlerim** listesine ekler; liste kalıcı olarak saklanır.
- Bir dizine tıklandığında o dizinin içindeki proje klasörlerini (alt dizinleri) alfabetik olarak listeler.
- Seçili projeyi sol taraftaki **Code ile Aç** butonu, `Enter` tuşu veya satıra çift tıklayarak VS Code ile açar.
- **Proje Oluştur** formu ile girilen isimde yeni bir klasör oluşturur, listeye ekler ve hemen VS Code ile açar.
- Klasör adını Windows kurallarına göre doğrular (boş ad, `<>:"/\|?*`, ayrılmış adlar, baştaki/sondaki nokta vb.).
- Türkçe karakterleri destekleyen Poppins yazı tipi, koyu tema, kaydırmalı listeler, klavye kısayolları ve bildirim baloncukları.

## Kurulum ve Derleme

### Depoyu Klonlama

```bat
git clone https://github.com/anomalydevv/ProjectCreatorStudio.git
cd ProjectCreatorStudio
```

### Gereksinimler

- Windows 10/11 (64-bit)
- [CMake](https://cmake.org/) 3.20 veya üzeri
- MinGW-w64 GCC (örn. [WinLibs](https://winlibs.com/)) ve `mingw32-make` — ya da Visual Studio 2022 derleyicisi
- İlk yapılandırma sırasında raylib 5.5'i indirmek için internet bağlantısı
- Projeleri açmak için [Visual Studio Code](https://code.visualstudio.com/) (`code` komutu PATH'te veya varsayılan kurulum konumunda)

### MinGW ile (önerilen)

Depo klasöründe `build.bat` dosyasını çalıştırın veya komutları elle girin:

```bat
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
```

İlk `cmake` çağrısı raylib 5.5 kaynak kodunu GitHub'dan indirip statik kütüphane olarak derler. Sonuç: `build\ProjectCreator.exe`. Yazı tipleri ve uygulama simgesi derleme sonrasında otomatik olarak `build\assets` klasörüne kopyalanır; bu yüzden `.exe` dosyasını `assets` klasöründen ayrı taşımayın.

### Visual Studio 2022 ile

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Çıktı: `build\Release\ProjectCreator.exe` (yanındaki `assets` klasörüyle birlikte).

## Kullanım

1. **Proje Dizini Ekle** butonuna basın ve Windows'un açılan klasör seçicisinden projelerinizi tuttuğunuz klasörü seçin.
2. Klasör, ana menüde kendi adıyla listeye eklenir. Aynı klasörü ikinci kez eklemek engellenir.
3. Listeden bir dizine tıklayın; o dizinin içindeki proje klasörleri sağdaki listede görünür.
4. Bir projeye tıklayıp soldaki **Code ile Aç** butonuna basın (veya satıra çift tıklayın / `Enter`'a basın).
5. Yeni proje oluşturmak için sol alttaki **Proje Adı** alanına bir isim yazıp **Proje Oluştur** butonuna basın veya `Enter`'a basın. Girilen adda klasör oluşturulur, seçilir ve VS Code ile açılır.
6. Bir dizini yalnızca uygulama listesinden çıkarmak için satırdaki **Kaldır** butonunu kullanın; bu işlem diskteki klasörü veya projeleri silmez.

### Klavye Kısayolları

| Bağlam | Tuş | İşlev |
| --- | --- | --- |
| Giriş alanı odaklı değilken | `Yukarı` / `Aşağı` | Proje seçimini değiştirir |
| Giriş alanı odaklı değilken | `Enter` | Seçili projeyi VS Code ile açar |
| Giriş alanı odaklıyken | `Enter` | Girilen adla yeni proje oluşturur |
| Giriş alanı odaklıyken | `Ctrl+V` | Panodaki metni yapıştırır |
| Giriş alanı odaklıyken | `Backspace` | Son karakteri siler |
| Giriş alanı odaklıyken | `Esc` | Alan odağını kaldırır |
| Dizin detay ekranı | `Esc` | Ana menüye döner |

Fare tekerleği, liste alanı üzerindeyken kaydırma yapar. Pencere yeniden boyutlandırılabilir (en küçük 1080×700).

## Verilerin Saklanması

Eklenen dizinlerin listesi şu dosyada tutulur:

```
%APPDATA%\ProjectCreator\directories.txt
```

- Her satırda bir klasörün UTF-8 tam yolu bulunur.
- Uygulama her açılışta listeyi okur; artık var olmayan klasörleri atlar.
- Yeni proje klasörleri yalnızca seçili dizinin içinde oluşturulur.
- Test veya taşınabilir kullanım için `PROJECT_CREATOR_DATA_DIR` ortam değişkeni veri klasörünü değiştirir.

> **Not:** Uygulama, dizin listesindeki proje klasörlerini silmez. **Kaldır** yalnızca kayıtlı dizini listeden çıkarır.

## Proje Yapısı

```
ProjectCreator/
├─ CMakeLists.txt          # raylib 5.5 FetchContent ve derleme hedefleri
├─ build.bat               # MinGW için hızlı derleme betiği
├─ assets/
│  ├─ app.ico / icon.png   # Uygulama simgesi
│  └─ fonts/               # Poppins (Regular, SemiBold, Bold) + OFL lisansı
├─ src/
│  ├─ main.c               # Pencere kurulumu ve giriş noktası
│  ├─ app.c / app.h        # Ekranlar, akış, form ve çizim mantığı
│  ├─ ui.c / ui.h          # Tema, yazı tipleri, ikonlar, butonlar
│  ├─ store.c / store.h    # Dizin listesinin kalıcı olarak saklanması
│  ├─ platform_win.c/.h    # Klasör seçici, dosya sistemi, VS Code başlatma
│  └─ app.rc               # EXE simge kaynağı
└─ README.md
```

## Teknik Notlar

- **raylib 5.5** CMake `FetchContent` ile sabit SHA-256 özeti kullanılarak indirilir; `BUILD_EXAMPLES` kapalıdır.
- Uygulama yalnızca Windows API'lerine dayanır: klasör seçici için COM `IFileOpenDialog`, dosya işlemleri için geniş karakterli (`...W`) Win32 fonksiyonları.
- Proje listesinde gizli/system klasörleri ve `.git`, `.vs`, `.idea` gibi nokta ile başlayan araç klasörleri gösterilmez.
- VS Code başlatıcısı sırasıyla `code.exe`, `code.cmd` (yanındaki `..\Code.exe` ile), `%LOCALAPPDATA%\Programs\Microsoft VS Code\Code.exe` ve `%ProgramFiles%\Microsoft VS Code\Code.exe` konumlarında aranır. VS Code, `CreateProcessW` ile arka planda başlatılır; uygulama arayüzü bloke olmaz.
- Proje adı doğrulaması: boş ad, kontrol karakterleri, `<>:"/\|?*`, baştaki nokta, sondaki nokta, 200'den uzun adlar ve `CON`, `PRN`, `AUX`, `NUL`, `COM1-9`, `LPT1-9` gibi ayrılmış adlar reddedilir. Aynı isimde klasör varsa işlem durdurulur.
- Yazı tipi: [Poppins](https://fonts.google.com/specimen/Poppins), SIL Open Font License 1.1 (`assets/fonts/OFL.txt`).

## Bilinen Sınırlar

- Yalnızca Windows içindir.
- Klasör adları için Windows'un standart yol uzunluğu sınırları geçerlidir; çok uzun yollarda platform katmanı `\\?\` önekini kullanır.
- Proje silme/taşıma veya dosya düzenleme özellikleri bu sürümün kapsamında değildir; bu işlemler VS Code veya Gezgin üzerinden yapılır.
- Ağ sürücülerinde klasör tarama hızı sürücüye bağlı olarak değişebilir.

## Lisans

Uygulama kaynak kodu bu depoda olduğu gibi sunulur. Üçüncü taraf bileşenler: raylib (zlib lisansı) ve Poppins yazı tipi (SIL OFL 1.1).
