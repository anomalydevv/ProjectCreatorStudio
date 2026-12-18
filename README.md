# Proje Oluşturucu

Windows üzerinde proje klasörlerini tek yerden yönetmeyi, yeni proje klasörleri oluşturmayı ve bunları tek tıkla Visual Studio Code ile açmayı sağlayan **raylib** tabanlı C masaüstü uygulaması.

> Depo: [anomalydevv/ProjectCreatorStudio](https://github.com/anomalydevv/ProjectCreatorStudio) · Uygulama içi başlık: **Proje Oluşturucu** · Sürüm: **v1.1.0**

## Ekran Görüntüleri

![Ana ekran — kayıtlı dizinler](docs/screenshots/main.png)

![Dizin detayı — projeler, seçili proje ve yeni proje formu](docs/screenshots/detail.png)

## Özellikler

- **Proje Dizini Ekle** butonu ile Windows'un yerel klasör seçicisini (`IFileOpenDialog`) açar.
- Seçilen klasörü kendi adıyla **Dizinler** listesine ekler; liste kalıcı olarak saklanır.
- Bir dizine tıklandığında içindeki proje klasörlerini alfabetik olarak listeler.
- Seçili projeyi **Code ile Aç** butonu, `Enter` tuşu veya satıra çift tıklayarak VS Code ile açar.
- **Proje Oluştur** formu ile girilen isimde yeni bir klasör oluşturur, listeye ekler ve hemen VS Code ile açar. Form, oluşturulacak klasör yolunu canlı olarak önizler.
- Klasör adını Windows kurallarına göre doğrular (boş ad, `<>:"/\|?*`, ayrılmış adlar, baştaki/sondaki nokta vb.).
- Kaydırmalı düz listeler, klavye kısayolları, bildirim çubuğu ve tam Türkçe karakter desteği.

### Arayüz (v1.1)

v1.1 ile arayüz baştan tasarlandı:

- **Sıcak kâğıt + mürekkep + tek sinyal turuncusu** paleti; gradyanlı koyu mor yerine teknik çizim kâğıdı dokusu.
- **IBM Plex Sans** (insan arayüzü) + **IBM Plex Mono** (yol, dizin, sayı ve kısayol bilgileri) yazı tipi ikilisi.
- Kart yığını yerine ince çizgilerle ayrılmış **düz tablo listeleri**, numaralı indeks rayı ve klavye ipucu şeridi.
- Seçili proje satırı mürekkep siyahı zemin + turuncu vurguyla işaretlenir; ana eylemler mürekkep/turuncu blok butonlardır.
- Uygulama simgesi, terminal istemini (`>_`) taşıyan yeni kimlikle güncellendi.

## İndirme

Hazır Windows derlemeleri için [Releases](https://github.com/anomalydevv/ProjectCreatorStudio/releases/latest) sayfasını kullanın:

| Dosya | Açıklama |
| --- | --- |
| `ProjectCreatorStudio.exe` | **Tek başına çalışan** 64-bit Windows uygulaması. Yazı tipleri ve simge exe içine gömülüdür; kurulum veya yanında ek dosya gerekmez. |
| `ProjectCreatorStudio-v1.1.0-win64.zip` | Aynı exe + açık `assets/` klasörü (yazı tipleri, lisans ve simge) + kısa kullanım notu. Taşınabilir paket. |

**Gereksinimler:** Windows 10/11 (64-bit). Projeleri açmak için [Visual Studio Code](https://code.visualstudio.com/) kurulu olmalı ve `code` komutu PATH'te bulunmalı ya da VS Code varsayılan konumda kurulu olmalıdır.

### İlk çalıştırma uyarısı

Tek başına indirilen exe imzasız olduğu için Windows SmartScreen "Windows korumalı bilgisayarınızı korudu" uyarısı gösterebilir. Dosyayı güvendiğiniz bu depodan indirdiyseniz **Ek bilgi → Yine de çalıştır** ile açabilirsiniz.

## Kurulum ve Derleme

### Gereksinimler

- Windows 10/11 (64-bit)
- [CMake](https://cmake.org/) 3.20 veya üzeri
- MinGW-w64 GCC (örn. [WinLibs](https://winlibs.com/)) ve `mingw32-make` — ya da Visual Studio 2022 derleyicisi
- İlk yapılandırma sırasında raylib 5.5'i indirmek için internet bağlantısı

### MinGW ile (önerilen)

Depo klasöründe `build.bat` dosyasını çalıştırın veya komutları elle girin:

```bat
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
```

İlk `cmake` çağrısı raylib 5.5 kaynak kodunu GitHub'dan indirip statik kütüphane olarak derler. Sonuç: `build\ProjectCreator.exe`.

Yazı tipleri ve simge exe içine gömülü olduğu için çıktı tek başına çalışır; derleme sonrasında `assets/` klasörü ayrıca `build\assets` altına da kopyalanır (geliştirme kolaylığı için).

### Visual Studio 2022 ile

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Çıktı: `build\Release\ProjectCreator.exe`.

## Kullanım

1. **Proje Dizini Ekle** butonuna basın ve açılan Windows klasör seçicisinden projelerinizi tuttuğunuz klasörü seçin.
2. Klasör, ana ekrandaki **Dizinler** listesine kendi adıyla eklenir. Aynı klasörü ikinci kez eklemek engellenir.
3. Listeden bir dizine tıklayın; o dizinin içindeki proje klasörleri sağdaki listede alfabetik olarak görünür.
4. Bir projeye tıklayıp soldaki **Code ile Aç** butonuna basın (veya satıra çift tıklayın / `Enter`'a basın).
5. Yeni proje oluşturmak için **Proje Adı** alanına bir isim yazıp **Proje Oluştur** butonuna basın veya `Enter`'a basın. Girilen adda klasör oluşturulur, seçilir ve VS Code ile açılır.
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
| Dizin detay ekranı | `Esc` | Ana ekrana döner |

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
├─ CMakeLists.txt              # raylib 5.5 FetchContent ve derleme hedefleri
├─ build.bat                   # MinGW için hızlı derleme betiği
├─ assets/
│  ├─ app.ico / icon.png       # Uygulama simgesi (>_ terminal işareti)
│  └─ fonts/                   # IBM Plex Sans + IBM Plex Mono (OFL.txt)
├─ docs/screenshots/           # README ekran görüntüleri
├─ src/
│  ├─ main.c                   # Pencere kurulumu ve giriş noktası
│  ├─ app.c / app.h            # Ekranlar, akış, form ve çizim mantığı
│  ├─ ui.c / ui.h              # Tema, tipografi, ikonlar, butonlar, panel/kart yardımcıları
│  ├─ store.c / store.h        # Dizin listesinin kalıcı olarak saklanması
│  ├─ platform_win.c/.h        # Klasör seçici, dosya sistemi, VS Code, gömülü font kaynakları
│  └─ app.rc                   # EXE simgesi ve gömülü RCDATA font kaynakları
└─ README.md
```

## Teknik Notlar

- **raylib 5.5** CMake `FetchContent` ile sabit SHA-256 özeti kullanılarak indirilir; `BUILD_EXAMPLES` kapalıdır. Uygulama yalnızca Windows API'lerine dayanır.
- **Gömülü fontlar:** IBM Plex TTF dosyaları `src/app.rc` içinde `RCDATA` kaynağı olarak exe'ye derlenir ve `LoadFontFromMemory` ile yüklenir. Bu sayede tek `exe` dosyası yeterlidir; `assets/fonts` klasörü yalnızca yedek/geliştirme amaçlıdır.
- **Klasör seçici:** COM `IFileOpenDialog` (`FOS_PICKFOLDERS`, `FOS_FORCEFILESYSTEM`, `FOS_PATHMUSTEXIST`).
- **Dosya sistemi:** Geniş karakterli (`...W`) Win32 fonksiyonları; uzun yollar için `\\?\` öneki; UTF-8 ↔ UTF-16 dönüşümleri.
- **Proje listesi:** Gizli/system klasörleri ve `.git`, `.vs`, `.idea` gibi nokta ile başlayan araç klasörleri gösterilmez; liste Windows'ta Türkçe karakterleri bozmadan sıralanır.
- **VS Code başlatma:** Sırasıyla `code.exe`, `code.cmd` (yanındaki `..\Code.exe` ile), `%LOCALAPPDATA%\Programs\Microsoft VS Code\Code.exe` ve `%ProgramFiles%\Microsoft VS Code\Code.exe` aranır. VS Code, `CreateProcessW` ile arka planda başlatılır; arayüz bloklanmaz.
- **Proje adı doğrulaması:** Boş ad, kontrol karakterleri, `<>:"/\|?*`, baştaki nokta, sondaki nokta, 200'den uzun adlar ve `CON`, `PRN`, `AUX`, `NUL`, `COM1-9`, `LPT1-9` gibi ayrılmış adlar reddedilir. Aynı isimde klasör varsa işlem durdurulur.
- **Tema:** `src/ui.c` içindeki `THEME` yapısı (kâğıt, mürekkep, turuncu, çizgi tonları). Yazı tipleri: IBM Plex Sans ve IBM Plex Mono, SIL Open Font License 1.1 (`assets/fonts/OFL.txt`).

## Bilinen Sınırlar

- Yalnızca Windows içindir.
- Klasör adları için Windows'un standart yol uzunluğu sınırları geçerlidir; çok uzun yollarda platform katmanı `\\?\` önekini kullanır.
- Proje silme/taşıma veya dosya düzenleme özellikleri bu sürümün kapsamında değildir; bu işlemler VS Code veya Gezgin üzerinden yapılır.
- Ağ sürücülerinde klasör tarama hızı sürücüye bağlı olarak değişebilir.
- Exe dosyası kod imzalama sertifikasıyla imzalanmamıştır.

## Lisans

Uygulama kaynak kodu bu depoda olduğu gibi sunulur. Üçüncü taraf bileşenler: raylib (zlib lisansı), IBM Plex Sans ve IBM Plex Mono (SIL Open Font License 1.1).
