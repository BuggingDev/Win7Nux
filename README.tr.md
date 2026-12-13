# Win7Nux

[![English](https://img.shields.io/badge/English-0969da?style=for-the-badge)](README.md)

**CachyOS veya Arch Linux üzerinde KDE Plasma 6’ya tek komutla Windows 7 görünümü kazandır.**

Win7Nux, wackyideas ve AeroShell ekibinin [AeroThemePlasma](https://gitgud.io/aeroshell/atp/aerothemeplasma)
projesini kurar, her parçasını senin yerine ayarlar ve sistem güncellemelerinden sonra çalışır tutar.

<img src="screenshots/desktop-taskmgr.png" alt="Win7Nux masaüstü ve Görev Yöneticisi" width="820">

| Görev Yöneticisi · İşlemler | Görev Yöneticisi · Performans |
| --- | --- |
| <img src="screenshots/taskmgr-processes.png" alt="Görev Yöneticisi, İşlemler sekmesi" width="400"> | <img src="screenshots/taskmgr-performance.png" alt="Görev Yöneticisi, Performans sekmesi" width="400"> |

**Gezgin · Bilgisayar**

<img src="screenshots/explorer-computer.png" alt="Gezgin, Bilgisayar penceresi" width="820">

---

## Kurulum

Terminali aç ve şunu yapıştır (fish, bash, zsh fark etmez):

```sh
curl -fsSL https://raw.githubusercontent.com/BuggingDev/Win7Nux/main/install.sh | bash
```

`sudo` parolası bir kez sorulur. Kurulum AeroThemePlasma, Run7, Explorer, Görev Yöneticisi ve
masaüstü araçlarını getirir. İlk kurulumun büyük kısmını AeroThemePlasma derlemesi alır.
Normal Arch veya CachyOS kurulumunun ardından yeniden başlat ve Windows 7 oturumunu aç.
Run7'yi **Alt+Space** ile açabilirsin.

Gerekenler: CachyOS ya da başka bir Arch tabanlı sistem, KDE Plasma 6.6 veya üstü, x86_64,
`/var` altında 4 GB boş alan, internet.
İsteğe bağlı paketler önce sistemin paket depolarında aranır. AUR gerekirse `paru` veya Arch'ın
kendi `makepkg` aracı kullanılır.

**Arch/WSL:** Aero veya Plasma oturumun zaten kuruluysa aynı komut Run7 ve masaüstü
araçlarını ve Win7Nux bakım penceresini günceller. Çalışan Wayland oturumunda Run7 ve Plasma kabuğu yeniden yüklenir.
Windows'taki bir Git çalışma kopyasını önce GitHub'a, ardından kendi Arch ortamına aktarmak için
Win7Nux klasöründe PowerShell'den `.\tools\sync-wsl.ps1` çalıştır. Betik varsayılan olarak
`Arch` dağıtımında `chun` hesabını kullanır.

## Neler kurulur

- **AeroThemePlasma**, kaynaktan derlenir: Aero cam efekti, Windows 7 görev çubuğu ve Başlat menüsü,
  pencere çerçeveleri, Aero Peek, Aero Snap, Flip 3D, Windows 7 sesleri, simgeleri ve imleçleri.
- **[Run7](components/run7/README.md):** Alt+Space ile uygulama ve dosya arama, hesap makinesi ve
  isteğe bağlı Gemini sekmesi. Kurulum kaynak kodunu bu depodan derler ve Run7'yi oturumla başlatır.
- **Giriş ekranı** için kurulum mevcut yöneticiyi kullanır. Windows 7 görünümlü SDDM ekranını
  seçmek için `--sddm` ile kur.
- **Açılış ekranı:** Plymouth kuruluysa Windows 7 açılış animasyonu
  ([PlymouthVista](https://github.com/furkrn/PlymouthVista)). Plymouth yoksa açılışa dokunulmaz.
- **Segoe UI:** Bilgisayarındaki Windows bölümünden salt okunur olarak kopyalanır. Windows yoksa
  Microsoft'un Windows 11 deneme kalıbından alınır (AUR `ttf-ms-win11-auto`). Bu depoda hiçbir
  Microsoft dosyası yoktur.
- **GTK uygulamaları:** Windows 7 teması ([Windows-7-Better](https://gitgud.io/Gamer95875/Windows-7-Better)).
- **Web tarayıcısı** seçimi sana aittir. `--waterfox` ile [Waterfox](https://www.waterfox.com)
  (AUR `waterfox-bin`) kurulur ve eski Chrome görünümüyle Windows 7 Aero çerçevesine alınır.
  [Geckium](https://github.com/Neo-Kitchenfox/Geckium) (MPL-2.0) ve
  [Aero UserChrome](https://gitgud.io/souris/aero-userchrome) (Souris, MPL-2.0). Bağlantılar ve
  Başlat menüsündeki İnternet öğesi Waterfox'ta açılır; kaldırınca önceki tarayıcın geri gelir.
  Görünüm varsayılan Waterfox profiline kurulur (profil yoksa Waterfox bir kez pencere açmadan
  başlatılıp profil oluşturulur); dosyaları kurulumda bu sayfalardan indirilir (Aero UserChrome'un
  resimleri Windows 7'den geldiği için bu depoda yoktur). Waterfox'un kendi görünümü kapatılır, yeni
  kenar çubuğunun yerine klasik kenar çubuğu gelir. Çerçevenin camını AeroThemePlasma'nın Aero Glass
  Blur efekti çizer. Geckium'un yükleyicisi `/opt/waterfox` içine kurulur ve yalnızca Geckium'un
  `chrome/utils` klasörü olan profillerde, o profilin `chrome` klasöründeki betikleri tarayıcının tam
  yetkisiyle çalıştırır; diğer profiller etkilenmez. Waterfox açıkken atlanır: kapattıktan sonra
  `win7nux waterfox` ile kur, `win7nux waterfox --undo` ile geri al. Bir tarayıcı teması çerçevenin
  üstünü boyar: Aero görünümü için Eklentiler > Temalar'da "Sistem teması — otomatik"i seç. Kurulu bir
  Firefox'a dokunulmaz.
- **Görev Yöneticisi:** Windows 7 Görev Yöneticisi'nin kopyası
  [TuxManager7](https://github.com/BuggingDev/TuxManager7) (Tux Manager'ın çatalı): aynı altı sekme,
  menüler, sütunlar, yeşil grafikler. Ctrl+Shift+Esc, görev çubuğunun ve Başlat düğmesinin sağ tık
  menüsü ve Ctrl+Alt+Del ekranı onu açar. Ctrl+Shift+L onu aynı Windows 7 görünümünde Windows 11
  Görev Yöneticisi'nin düzenine geçirir; View > App Theme menüsü iki düzene de koyu tema verir.
  Kaynaktan derlenir; her ayrıntının kaynağı
  [burada](https://github.com/BuggingDev/TuxManager7/blob/master/docs/windows7.md).
- **Explorer (Bilgisayar penceresi):** Windows 7 Explorer'ının kopyası
  [Linux Explorer](https://github.com/BuggingDev/linux-explorer) (actuallyaridan'ın linux-explorer'ının
  çatalı). Bilgisayar sayfası diskleri Windows 7'deki gruplarla, kapasite çubuklarıyla ve boyut
  yazımıyla gösterir. Alttaki ayrıntılar bölmesi Çalışma grubu, İşlemci ve Bellek bilgisini yazar. Sol
  bölmede Sık Kullanılanlar, Kitaplıklar, Bilgisayar ve Ağ vardır. Sık Kullanılanlar'da Windows 10/11'in
  Hızlı erişimi gibi sabitlenmiş klasörler (Windows 7 atlama listesi iğnesiyle) ve sık girilen klasörler
  kendiliğinden çıkar. Windows 11'in sekmeleri Windows 7 görünümüyle adres çubuğunun altındadır
  (Ctrl+T, Ctrl+W, Ctrl+Tab, orta tık arka planda sekme açar). Win+E ve Başlat menüsündeki Bilgisayar
  onu açar. Klasörler ve diğer programların "klasörü aç" istekleri de onda açılır. Dolphin'in yerini
  alır: kurulum Dolphin'i kaldırır (`--keep-dolphin` ile kalır). Denetim Masası da içindedir.
  Kaynaktan derlenir; her ayrıntının kaynağı
  [burada](https://github.com/BuggingDev/linux-explorer/blob/win7/docs/windows7.md).
- **Görev çubuğu menüsü:** Görev çubuğu düğmesine sağ tıklayınca Windows 7 atlama listesi açılır, Windows 11
  kadar sade: Görevler (uygulamanın kendi eylemleri), uygulamanın adı, Görev çubuğuna sabitle/kaldır,
  Görevi sonlandır (uygulamayı yardımcı süreçleriyle kapatır) ve Pencereyi kapat.
- **Orta tık** KWin’in yanıt vermiyor olarak işaretlediği tekil Wayland uygulamasını
  hemen sonlandırır. Aynı süreçte yanıt veren başka bir pencere varsa zorla kapatmaz.
  Gruplarda ve diğer görevlerde SevenTasks ayarı geçerlidir. Varsayılan eylem yeni
  örnek açar. Zorla kapatma kaydedilmemiş değişiklikleri kaybettirebilir.
- **Ses:** Görev çubuğundaki ses simgesine tıklayınca Windows 11'deki gibi her uygulama kendi
  kaydırıcısıyla listelenir. Görünüm Windows 7'nin kaydırıcısı, ses düzeyi göstergesi ve sessiz
  düğmeleridir. Bölüm adları Windows 7'nin Ses Düzeyi Karıştırıcısı'ndaki gibidir: Device,
  Applications, System Sounds. Mikrofon düğmesi yoktur. Karıştırıcı bu panelin kendisidir:
  Windows'taki gibi bir kez ses çalmış her uygulama, şu an sessiz olsa da açık kaldığı sürece
  listelenir ve kapanınca kaybolur. Her uygulama tek satırdır (sekmeleri, yardımcı süreçleri ve
  flatpak adı birleşir). Sessiz bir uygulamaya verilen ses düzeyi ve sessiz ayarı bir sonraki sesinde
  uygulanır.
- **Masaüstü araçları:** Windows 7 tarzı Saat, Takvim, CPU Ölçer ve Media Player (Plasma pencere öğeleri,
  çizimleri Win7Nux'un). Üzerine gelince sağda kapat, boyut, seçenekler ve taşıma tutamacı çıkar;
  sağ tık menüsünde Taşı, Boyut, Opaklık ve Aracı kapat vardır. Masaüstünde sağ tık >
  pencere öğesi ekle ile eklenir.
  Media Player, LRCLIB'den gelen sözlerde zaman damgalı kelimeleri sırayla aydınlatır ve çalan satırı
  takip eder. Sözleri kaydırabilir ve oynatıcı destekliyorsa bir satıra tıklayarak şarkıda o noktaya
  gidebilirsiniz.
  Seçenekler > Görünüm'den bir renk paleti seçip önizleyebilir, kapağı küçültebilir veya yalnızca
  kontrolleri gösterebilirsiniz. Söz panelinin yüksekliği Sözler sekmesinden ayarlanır.
  [Kendi widget'ınızı şablondan oluşturun](docs/widgets.md#kendi-widgetınızı-yazın).
- **Win+Z** veya görev çubuğunun sağındaki bölmeli pencere düğmesi beş
  düzen açar. 1–5 ile düzeni seçin, ayırıcıyı ayarlayın ve diğer pencereleri
  önizlemelerden seçin. Esc yerleştirmeyi iptal eder. Ortak kenarı sürükleyin
  veya tek pencerenin görev menüsünden grubu geri çağırın. Tek pencere için açılır
  listeden bölge numarasını seçin. Aynı ekranda ve masaüstünde bir grubu
  geri getirmek için seçiciyi yeniden açıp grubun adına tıklayın. Pencerelerden
  biri kapanınca veya oturum sonlanınca grup silinir.
- **Klavye kısayolları:** Windows 7'ninkiler. Win+Yukarı ekranı kaplatır, Win+Aşağı geri yükler ya da
  simge durumuna küçültür, Win+Shift+Yukarı pencereyi ekranın boyu kadar uzatır, Win+Shift+Sol/Sağ
  diğer ekrana taşır. Win+M hepsini küçültür (Win+Shift+M geri getirir), Win+D masaüstünü gösterir,
  Win+Home (Aero Shake) etkin pencere dışındakileri küçültür. Win+Space masaüstüne bakar; KWin tuşun
  bırakıldığını görmediği için tekrar basınca biter. Win+E Bilgisayar, Win+R Çalıştır, Win+F Başlat
  menüsünde arama, Win+Pause Sistem, Win+U erişilebilirlik ayarları, Win+P ekran seçimi, Win+Esc
  büyüteçten çıkar. Win+Shift (ikisi birlikte basılıp bırakılınca) Komut İstemi'ni açar: Explorer
  odaktaysa seçili klasörde, seçili dosyanın klasöründe ya da pencerenin gösterdiği klasörde, yoksa
  ev klasöründe. Sanal masaüstleri Windows 10'daki gibidir: Ctrl+Win+D yeni masaüstü açıp ona geçer,
  Ctrl+Win+Sol/Sağ yandaki masaüstüne geçer (ilk ve sonda durur), Ctrl+Win+F4 bulunduğunuz
  masaüstünü kapatır ve pencerelerini soldakine taşır. Birden çok masaüstü varken görev çubuğunda,
  bildirim alanının solunda her masaüstü için küçük bir nokta görünür; sizinki doludur.
  Hepsi `lib/shortcuts.sh` dosyasındaki tek tablodadır.
- **Çalıştır:** Explorer'ın `explorer --run` kutusu Başlat düğmesinin üstünde açılır. Yazılan
  programı, klasörü, dosyayı ya da web adresini açar; `cmd`, `control`, `taskmgr` ve `notepad` kısa
  adlarını tanır ve geçmişi hatırlar.
- **Başlat menüsünde sağ tık:** bir programa sağ tıklayınca Windows 7 menüsü çıkar: Başlat Menüsüne
  Sabitle, Yönetici olarak çalıştır (pkexec), Dosya konumunu aç, Görev Çubuğuna Sabitle, Kaldır
  (Programlar ve Özellikler). Kalıcı listede, son programlarda, Tüm Programlar'da ve aramada aynıdır.
- **Küçük ayrıntılar:** cmd görünümlü *Komut İstemi* (`C:\Windows\system32\cmd.exe`), masaüstünde
  Geri Dönüşüm Kutusu, Windows tuşu Başlat menüsünü açar, Başlat menüsünde Oyunlar, Win+Tab = Flip 3D,
  Alt+Tab = Aero küçük resimler, Windows 7 animasyon hızı. Hesabının resmi yoksa Windows 7'deki gibi
  bir resim (Plasma'nın ayçiçeği avatarı) atanır. Başka paketlerin getirdiği geliştirici araçları
  (Qt Designer, CMake GUI gibi) Başlat menüsünde ve aramasında görünmez.

## Masaüstü profilleri

**Günlük** profil, dosya içeriği indekslemesini açar. **Hafif** profil, Baloo dosya indekslemesini
kapatır ve Discover bildirim aracını bir sonraki girişte durdurur.

**Explorer → Denetim Masası → Sistem ve Güvenlik → Win7Nux** profilleri, bakım işlemlerini ve araç
ayarlarını açar. Win7Nux'u Başlat menüsünden de açabilirsin. Bir yedeği içe aktarmadan önce
aynı türden araçları masaüstüne ekle. Ayarlar her türün örnek sırasıyla eşleştirilir.

Bakım penceresinde **F5** ile durumu yenileyebilir, **Durumu kopyala** ile raporu
panoya alabilirsin. Masaüstü araçları galerisinde **Ctrl+F** arama metnini seçer.
Araç listesinde **Page Up** ve **Page Down** sayfa değiştirir, **Home** ve **End**
ilk ve son araca gider.

## Oyunlar

`win7nux game on`, bu oturumun maksimum performans planıdır: CPU yöneticisini ve enerji tercihini
performansa (power-profiles-daemon varsa onun üzerinden, yoksa doğrudan) alır, swappiness'i düşürür;
önceki değerler saklanır ve `win7nux game off` hepsini geri yükler. `win7nux game status` geçerli
değerleri gösterir, `win7nux game install` GameMode ve kalıcı ayarları kurar (bunlar
Win7Nux ile birlikte de kurulur): `/etc/sysctl.d` ve `/etc/security/limits.d` içinde yükseltilmiş
`vm.max_map_count`, `vm.page-cluster=0` ve dosya sınırları, ayrıca sistem genelinde bir
`/etc/gamemode.ini` (performans yöneticisi, renice, IO önceliği, oyun çalışırken split-lock
azaltımının kapatılması).

Steam'de oyunları `gamemoderun %command%` ile başlat — GameMode iyileştirmelerini yalnızca oyun
çalışırken uygular, sonrasında sistemi geri yükler. MangoHud isteğe bağlıdır
(`sudo pacman -S mangohud`); kuruluysa `mangohud gamemoderun %command%` katmanı da ekler.
Birden çok oyun aynı anda çalışabilir; GameMode onları sayar. Burada GPU hız aşırtması
yapılmaz.

Başlangıç seçeneklerini hiç ayarlamana gerek yok: `win7nux game install` ayrıca Steam ve Proton
oyunlarını başlarken fark edip GameMode'a kaydeden, çıkarken kaydını silen küçük bir izleyici
servisini etkinleştirir (`win7nux game auto off` izleyiciyi durdurur). Oturum ortamı kurulumda bir kez
boyutlandırılır — sürücülerin budamadığı büyük shader önbellekleri, `PROTON_USE_NTSYNC=1` —
ve `ntsync` çekirdek modülü destekleyen çekirdekte (6.14+) açılışta yüklenir.

Tam ekran oyunlarda ekran yırtılmasına (tearing) izin verilir: en düşük gecikme, VRR ile uyumlu.
Aero efektleri yalnızca masaüstü pencerelerinde çalışır.

## Güncellemeler kendiliğinden

- KDE veya Qt güncellenince pacman kurulumu tamamlar, Aero derlemesi arka planda başlar. Uyumlu
  derleme hazır olana kadar giriş ekranından **Plasma** oturumunu açabilirsin. Bakım zamanlayıcısı
  bekleyen derlemeleri yeniden dener.
- Qt tek başına güncellense de kurulu sürüme ait özgün Plasma dosyaları geri yüklenir.
  Aynı paket sürümü yeniden kurulursa uyumlu Aero derlemesi önbellekten gelir.
- `win7nux rollback`, varsa kurulu KDE ve Qt sürümleriyle uyumlu önceki Aero derlemesini geri
  yükler. WSL'de ve `--addons` seçeneğiyle önceki Run7 ve araç paketleri geri gelir.
- Aero kurtarması etkinleştirilmiş WSL'de aynı RDP bağlantısı, derleme hazırlanırken bir sonraki
  açılışta standart Plasma'yı açar. Bu oturum kendi masaüstü ayarlarını kullanır. Durumu
  `win7nux status` ile görebilirsin.

## Komutlar

| Komut | Ne yapar |
| --- | --- |
| `win7nux status` | sürümler ve son derleme sonucu |
| `win7nux repair` | Windows 7 ayarlarını yeniden yazar |
| `win7nux rebuild` | AeroThemePlasma'yı en yeni kaynaktan derler |
| `win7nux update` | Win7Nux'u ve AeroThemePlasma'yı günceller |
| `win7nux update --addons` | Run7 ve masaüstü araçlarını günceller |
| `win7nux fonts [KLASÖR]` | Segoe UI'ı bir klasörden ya da Windows bölümünden kurar |
| `win7nux waterfox` | Waterfox'u eski Chrome görünümüyle Aero çerçevesine alır (Geckium) |
| `win7nux waterfox --undo` | Waterfox'u Aero çerçevesinden geri alır (`repair` ve `update` geri koymaz) |
| `win7nux rollback [--addons]` | önceki uyumlu Aero derlemesini veya araç paketlerini geri yükler |
| `win7nux mpv import [DOSYA]` | [MPV için WMP 12 görünümü](docs/daily.md#mpv) ve kısayolları etkinleştirir |
| `win7nux daily` | [Günlük kullanım](docs/daily.md) için eksik araçları, dosya ilişkilerini ve boş alanı gösterir |
| `win7nux profile daily\|light` | Günlük veya Hafif profili uygular |
| `win7nux game [on\|off\|status\|install]` | bu oturum için maksimum performans oyun modu; `install` GameMode kurar (MangoHud isteğe bağlıdır) |
| `win7nux widgets export\|import DOSYA` | Win7Nux araçlarının ayarlarını taşır |
| `win7nux uninstall` | her şeyi kaldırır, eski ayarlarını geri getirir |

Kurulum seçenekleri arasında `--sddm`, `--waterfox`, `--profile=light`, `--no-plymouth`,
`--no-gtk`, `--no-ms-fonts`, `--addons` ve `--reboot` bulunur.

```sh
curl -fsSL https://raw.githubusercontent.com/BuggingDev/Win7Nux/main/install.sh | bash -s -- --no-plymouth
```

Otomatik testler ve donanım kontrolleri için [sürüm doğrulama kılavuzuna](docs/release-checks.md) bakabilirsin.

## Kaldırma

```sh
win7nux uninstall
```

Eski KDE/GTK ayarların (`~/.local/state/win7nux/backup-original`), giriş yöneticin, giriş ekranı
teman ve açılış ekranın geri gelir. Kurulum Dolphin'i kaldırdıysa yeniden kurulur. Kopyalanan Windows
yazı tipleri `/usr/local/share/fonts/win7nux` içinde kalır.

---

## Nasıl çalışır?

| Bileşen | Konum |
| --- | --- |
| Kaynak kodu ve derleme dosyaları | `/var/lib/win7nux` (yalnızca root) |
| Derleme günlüğü | `/var/log/win7nux/build.log` |
| Betikler ve komut | `/usr/local/lib/win7nux`, `/usr/local/bin/win7nux` |
| pacman kancaları | `/etc/pacman.d/hooks/` altında `10-win7nux-guard.hook`, `80-win7nux-hidden-apps.hook` ve `90-win7nux-rebuild.hook` |
| Gizlenen geliştirici araçları | `config/hidden-apps.txt` listesindeki menü girdilerinin `NoDisplay=true` ayarlı kopyaları `/usr/local/share/applications` altında |
| Yeniden deneme zamanlayıcısı | `win7nux-heal.timer` yalnızca bekleyen bir derleme varsa çalışır |
| Görev Yöneticisi | `/usr/local/bin/taskmgr` (TuxManager7), ayarları `~/.config/TuxManager7` altında |
| Run7 | `/usr/local/bin/run7`, otomatik başlatma dosyası `/etc/xdg/autostart/run7.desktop` |
| Gezgin | `/usr/local/bin/explorer`, kullandığı libAeroQt kitaplığı `/usr/lib/libAeroQt.so*` |

Win7Nux her AeroThemePlasma bileşenini ayrı bir dizinde derler. Ardından rsync ile dosyaları
`/` altına kopyalar. rsync tamamlanan dosyaları yeniden adlandırarak yerlerine koyduğu için KWin
ve Plasma yarım yazılmış kitaplıkları yüklemez. Her `libplasma` güncellemesinden sonra pacman
kancası AeroThemePlasma dosyalarını yeniden uygular. `win7nux uninstall` özgün paketi geri yükler.

### Başlat menüsü ve masaüstü

Win7Nux, Seven Start menüsünü Plasma’ya uygulama başlatıcısı olarak tanıtır. Böylece Windows
tuşu menüyü açar. Sağ sütunda Oyunlar görünür. Başlat düğmesi, görev çubuğu ve Ctrl+Alt+Del
menüsündeki Görev Yöneticisi seçenekleri TuxManager7’yi çalıştırır. Bilgisayar seçeneği
Gezgin’in Bilgisayar sayfasını açar.

`config/sevenstart` yamaları son kullanılan programları tekilleştirir ve sabitlenmiş programları
bu listeden çıkarır. Her derlemede yamalar özgün dosyalara uygulanır. Bir yama artık
uygulanamıyorsa Win7Nux onu atlar ve derleme günlüğüne kaydeder.

`config/desktopcontainment` yaması Kişiselleştir bölümüne Masaüstü Araçları sayfasını ekler.
Win7Nux her çalıştırmada sayfayı yeniden kopyalar. Yama uygulanamazsa mevcut ayarlar korunur.

### Ses denetimleri

`config/volume` içindeki ses paneli, AeroThemePlasma ses karıştırıcısının görsellerini,
plasma-pa’yı ve Plasma görev yöneticisini kullanır. PipeWire ses akışını yalnızca oynatma
sırasında tuttuğu için panel uygulamaların adını, simgesini, ses düzeyini ve sessiz durumunu
`~/.config/win7nux-volumerc` dosyasında saklar. Uygulamanın penceresi açık kaldığı sürece
ses düzeyini değiştirebilirsin.

Sistem tepsisi panelin altına ikinci bir Karıştırıcı bağlantısı veya sabitleme düğmesi eklemez.
Ses Düzeyi Karıştırıcısı’nda mikrofon sütunu yoktur. Yeni bir sürüm yamayla uyumsuzsa özgün
panel kullanılır ve durum derleme günlüğüne yazılır.

### Görev Yöneticisi ve Gezgin

TuxManager7, qmake ile derlenir. Kurulum menü girdisini ve Ctrl+Shift+Esc kısayolunu ekler.
Yalnızca Qt’ye bağlı olduğu için KDE güncellemelerinden sonra da çalışır.

Ardından CMake ile libAeroQt ve Gezgin derlenir. Arch’ın yükleyicisi `/usr/local/lib` dizinini
aramadığı için libAeroQt `/usr` altına, Gezgin ise `/usr/local` altına kurulur. Win7Nux klasörleri
ve Win+E kısayolunu Gezgin’e bağlar. Diğer uygulamaların dosya konumunu açmasını sağlayan
`org.freedesktop.FileManager1` hizmeti `/usr/local/share/dbus-1/services` altındadır.
D-Bus bu dizini Dolphin’in hizmet dizininden önce arar.

Gezgin çalışmaya başladığında kurulum, Dolphin’i ve eklentilerini `pacman -Rn` ile kaldırır.
Bu komut, Gezgin’in kullandığı KDE kitaplıklarını korur. Kaldırılan paketler, gerektiğinde
geri yüklenebilmeleri için `/var/lib/win7nux/state/dolphin-removed` dosyasına kaydedilir.
Başka bir paket Dolphin’e bağlıysa Dolphin kurulu kalır ve Başlat menüsünde gizlenir.
Gezgin veya Görev Yöneticisi derlenemezse masaüstü kurulumu devam eder. Zamanlayıcı daha sonra
derlemeyi yeniden dener.

## Katkıda bulunanlar

- [AeroThemePlasma](https://gitgud.io/aeroshell/atp/aerothemeplasma): Windows 7 görünümünü hazırlayan wackyideas ve AeroShell ekibi
- [PlymouthVista](https://github.com/furkrn/PlymouthVista): furkrn
- [Tux Manager](https://github.com/benapetr/TuxManager): Petr Bena ve katkıda bulunanlar (GPL-3.0-or-later),
  [TuxManager7](https://github.com/BuggingDev/TuxManager7) projesinin temeli
- [linux-explorer](https://github.com/actuallyaridan/linux-explorer): actuallyaridan (GPL-3.0), [Linux Explorer](https://github.com/BuggingDev/linux-explorer) çatalının temeli
- [libAeroQt](https://gitgud.io/atmk/libaero-qt): atmk (AGPL-3.0)
- [Windows-7-Better](https://gitgud.io/Gamer95875/Windows-7-Better): Gamer95875
- [Selawik](https://github.com/microsoft/Selawik): Microsoft (SIL OFL), Segoe UI bulunamadığında kullanılan yazı tipi

Win7Nux’un Microsoft ile bağlantısı yoktur ve Microsoft tarafından desteklenmez.
Windows ve Windows 7, Microsoft Corporation’ın ticari markalarıdır.
