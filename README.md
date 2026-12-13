# Win7Nux

**TR:** CachyOS / Arch Linux + KDE Plasma 6 için tek komutla Windows 7 görünümü.
**EN:** The Windows 7 look on CachyOS / Arch Linux with KDE Plasma 6, in one command.

Win7Nux, wackyideas ve AeroShell ekibinin [AeroThemePlasma](https://gitgud.io/aeroshell/atp/aerothemeplasma)
projesini kurar, her parçasını senin yerine ayarlar ve sistem güncellemelerinden sonra çalışır tutar.
Win7Nux installs [AeroThemePlasma](https://gitgud.io/aeroshell/atp/aerothemeplasma) by wackyideas and the
AeroShell team, configures every part of it for you and keeps it working across system updates.

<img src="screenshots/desktop-taskmgr.png" alt="Win7Nux desktop with Task Manager" width="820">

| Görev Yöneticisi / Task Manager | |
| --- | --- |
| <img src="screenshots/taskmgr-processes.png" alt="Task Manager, Processes tab" width="400"> | <img src="screenshots/taskmgr-performance.png" alt="Task Manager, Performance tab" width="400"> |

**Explorer: Bilgisayar / Computer**

<img src="screenshots/explorer-computer.png" alt="Explorer, Computer window" width="820">

---

## Türkçe

### Kurulum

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

### Neler kurulur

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
- **Orta tık = zorla kapat:** Çalışan bir uygulamanın görev çubuğu düğmesine orta tıklayınca uygulama
  beklemeden, yardımcı süreçleriyle birlikte zorla kapatılır (gruplanmış düğmede gruptaki tüm
  uygulamalar). Kaydedilmemiş veri sorulmadan gider. Çalışmayan sabitlenmiş düğmede orta tık eskisi
  gibi çalışır.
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

### Masaüstü profilleri

**Günlük** profil, dosya içeriği indekslemesini açar. **Hafif** profil, Baloo dosya indekslemesini
kapatır ve Discover bildirim aracını bir sonraki girişte durdurur.

**Explorer → Denetim Masası → Sistem ve Güvenlik → Win7Nux** profilleri, bakım işlemlerini ve araç
ayarlarını açar. Win7Nux'u Başlat menüsünden de açabilirsin. Bir yedeği içe aktarmadan önce
aynı türden araçları masaüstüne ekle. Ayarlar her türün örnek sırasıyla eşleştirilir.

Bakım penceresinde **F5** ile durumu yenileyebilir, **Durumu kopyala** ile raporu
panoya alabilirsin. Masaüstü araçları galerisinde **Ctrl+F** arama metnini seçer.
Araç listesinde **Page Up** ve **Page Down** sayfa değiştirir, **Home** ve **End**
ilk ve son araca gider.

### Oyunlar

Win7Nux oyunlara dokunmaz. Tam ekran oyunlarda ekran yırtılmasına (tearing) izin verilir: en düşük
gecikme, VRR ile uyumlu. Aero efektleri yalnızca masaüstü pencerelerinde çalışır.

### Güncellemeler kendiliğinden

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

### Komutlar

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
| `win7nux widgets export\|import DOSYA` | Win7Nux araçlarının ayarlarını taşır |
| `win7nux uninstall` | her şeyi kaldırır, eski ayarlarını geri getirir |

Kurulum seçenekleri arasında `--sddm`, `--waterfox`, `--profile=light`, `--no-plymouth`,
`--no-gtk`, `--no-ms-fonts`, `--addons` ve `--reboot` bulunur.

```sh
curl -fsSL https://raw.githubusercontent.com/BuggingDev/Win7Nux/main/install.sh | bash -s -- --no-plymouth
```

### Kaldırma

```sh
win7nux uninstall
```

Eski KDE/GTK ayarların (`~/.local/state/win7nux/backup-original`), giriş yöneticin, giriş ekranı
teman ve açılış ekranın geri gelir. Kurulum Dolphin'i kaldırdıysa yeniden kurulur. Kopyalanan Windows
yazı tipleri `/usr/local/share/fonts/win7nux` içinde kalır.

---

## English

### Install

Open a terminal and paste (works in fish, bash and zsh):

```sh
curl -fsSL https://raw.githubusercontent.com/BuggingDev/Win7Nux/main/install.sh | bash
```

The installer asks for your `sudo` password once and includes Run7, Explorer, Task Manager and
the desktop gadgets. On a native Arch or CachyOS install, reboot and open the Windows 7 session.
On Arch in WSL with an existing Plasma or Aero session, the same command refreshes Run7 and the
gadgets and Win7Nux Control Center. On an existing native Plasma desktop, `win7nux update --addons` applies those updates.

Requirements: CachyOS or another Arch-based system, KDE Plasma 6.6 or newer, x86_64, 4 GB free under
`/var`, internet.
The installer checks your package repositories for optional packages first. It uses `paru` or
Arch's `makepkg` if a package comes from the AUR.

### What you get

- **AeroThemePlasma**, built from source: Aero glass, the Windows 7 taskbar and Start menu, window
  frames, Aero Peek, Aero Snap, Flip 3D, Windows 7 sounds, icons and cursors.
- **[Run7](components/run7/README.md):** open with Alt+Space to search apps and files, calculate or
  open the optional Gemini tab. Setup builds it from the sources in this repository.
- **Login screen.** Setup uses your current display manager. Pass `--sddm` to choose the Windows 7
  style SDDM screen.
- **Boot screen:** the Windows 7 boot animation ([PlymouthVista](https://github.com/furkrn/PlymouthVista))
  if Plymouth is installed. Without Plymouth the boot setup is left alone.
- **Segoe UI:** copied read-only from a Windows partition on the computer, or, without Windows, taken
  from Microsoft's Windows 11 evaluation image (AUR `ttf-ms-win11-auto`). This repository contains no
  Microsoft files.
- **GTK apps:** the [Windows-7-Better](https://gitgud.io/Gamer95875/Windows-7-Better) theme.
- **Web browser.** Pass `--waterfox` to install and select [Waterfox](https://www.waterfox.com)
  (AUR `waterfox-bin`) with the old Chrome look inside a Windows 7 Aero frame.
  [Geckium](https://github.com/Neo-Kitchenfox/Geckium) (MPL-2.0) with
  [Aero UserChrome](https://gitgud.io/souris/aero-userchrome) (Souris, MPL-2.0). Links and the
  Start menu's Internet item open in Waterfox; uninstalling brings your previous browser back. The
  look goes into the default Waterfox profile (without one, Waterfox is started once without a
  window to make it); the files are downloaded from those pages at install time (Aero UserChrome's
  pictures come from Windows 7, so they are not in this repository). Waterfox's own style is turned
  off and the classic sidebar replaces the new one. The glass of the frame is drawn by
  AeroThemePlasma's Aero Glass Blur effect. Geckium's loader goes into `/opt/waterfox` and, only
  for profiles that contain Geckium's `chrome/utils`, runs the scripts in that profile's `chrome`
  folder with the browser's full privileges; other profiles are not affected. While Waterfox runs
  it is skipped: close it, then run `win7nux waterfox`; `win7nux waterfox --undo` takes it out
  again. A browser theme paints over the frame: pick "System theme — auto" in Add-ons > Themes for
  the Aero look. An installed Firefox is left alone.
- **Task Manager:** a copy of the Windows 7 Task Manager,
  [TuxManager7](https://github.com/BuggingDev/TuxManager7) (a fork of Tux Manager): the same six tabs,
  menus, columns and green graphs. Ctrl+Shift+Esc, the right-click menus of the taskbar and the Start
  button, and the Ctrl+Alt+Del screen open it. Ctrl+Shift+L switches it to the layout of the
  Windows 11 Task Manager in the same Windows 7 look, and View > App Theme gives both layouts a dark
  theme. Built from source; every detail has a
  [source](https://github.com/BuggingDev/TuxManager7/blob/master/docs/windows7.md).
- **Explorer (Computer window):** a copy of Windows 7's Explorer,
  [Linux Explorer](https://github.com/BuggingDev/linux-explorer) (a fork of actuallyaridan's
  linux-explorer). The Computer page shows the drives in Windows 7's groups, with its capacity bars and
  size format. The details pane shows the Workgroup, Processor and Memory. The navigation pane has
  Favorites, Libraries, Computer and Network. Like Windows 10 and 11's Quick access, Favorites lists
  the pinned folders, which have Windows 7's jump list pin, and then the folders used most, which
  appear on their own. Windows 11's tabs are under the address bar in the Windows 7 look: Ctrl+T,
  Ctrl+W and Ctrl+Tab work, and a middle click opens a folder in a background tab. Win+E and Computer
  in the Start menu open it. Folders open in it, and so do other programs' requests to show a folder.
  It replaces Dolphin: the installer removes Dolphin unless you pass `--keep-dolphin`. The Control
  Panel is part of it. Built from source; every detail has a
  [source](https://github.com/BuggingDev/linux-explorer/blob/win7/docs/windows7.md).
- **Taskbar menu:** right-clicking a taskbar button opens the Windows 7 jump list, as plain as Windows
  11's: Tasks (the app's own actions), the app's name, Pin to/Unpin from taskbar, End task (ends the
  app with its helper processes) and Close window.
- **Middle click = force kill:** middle-clicking a running app's taskbar button kills it at once, with
  its helper processes (a grouped button: every app in the group). Unsaved work is lost without a
  prompt. On a pinned app that isn't running, middle click works as before.
- **Volume:** clicking the volume icon on the taskbar lists every application with its own slider, as
  Windows 11 does, drawn with Windows 7's slider, level meter and mute buttons. The sections are named
  as in Windows 7's Volume Mixer: Device, Applications, System Sounds. There are no microphone
  controls. The flyout is the mixer: as in Windows, an application that has played sound once stays
  listed while it is open, silent or not, and goes when it quits. Each application is one row (its
  tabs, helper processes and flatpak name are merged). A volume or mute set while an application is
  silent applies to its next sound.
- **Desktop gadgets:** Windows 7 style Clock, Calendar, CPU Meter and Media Player (Plasma widgets
  with Win7Nux's own artwork). On hover a strip at the right edge offers close, size, options and a
  drag grip; the right-click menu has Move, Size, Opacity and Close gadget. A gadget is moved by
  dragging it anywhere, its buttons included. Personalize has a Desktop Gadgets page: double-click a
  gadget there to add it to the top right of the screen, and set the size, opacity and options of
  those on the desktop. The Media Player shows what any MPRIS player plays (music players,
  browsers) in an Aero card with album art, playback controls and a seek bar. Resize the card or
  choose Small, Medium or Large in Personalize. The lyrics pane follows the current line and lights
  up individual words when LRCLIB supplies their timestamps. Scroll the lyrics, click a timed line
  to seek when the player supports it, or use Follow playback to return to the current line.
  Lyrics lookup sends the title, artist, album and duration to LRCLIB (lrclib.net) and can be turned
  off in the gadget's options.
  Options > Appearance has color presets with a preview, album cover sizes and track text
  alignment. The Lyrics page sets the lyrics pane height.
  [Build a widget from the Win7Nux starter](docs/widgets.md#write-a-widget).
- **Keyboard shortcuts:** Windows 7's. Win+Up maximizes, Win+Down restores or minimizes, Win+Shift+Up
  stretches the window to the screen's height, Win+Shift+Left/Right moves it to the other monitor.
  Win+M minimizes all windows (Win+Shift+M brings them back), Win+D shows the desktop, Win+Home (Aero
  Shake) minimizes all but the active window. Win+Space peeks at the desktop; KWin does not see the
  key being released, so pressing it again ends the peek. Win+E Computer, Win+R Run, Win+F Start menu
  search, Win+Pause System, Win+U accessibility settings, Win+P display switching, Win+Esc leaves the
  magnifier. Win+Shift (both pressed and let go) opens the Command Prompt: with Explorer focused, in the
  selected folder, the selected file's folder or the folder the window shows; otherwise in the home
  folder. Virtual desktops work as in Windows 10: Ctrl+Win+D adds a desktop and goes to it,
  Ctrl+Win+Left/Right go to the one next to it (stopping at the first and the last), Ctrl+Win+F4
  closes the one you are on and moves its windows to the one on its left. With more than one desktop,
  the taskbar shows a small dot per desktop left of the notification area, yours filled.
  They are all in one table in `lib/shortcuts.sh`.
- **Run:** Explorer's `explorer --run` box opens above the Start button. It opens the program, folder,
  file or web address typed in, knows the short names `cmd`, `control`, `taskmgr` and `notepad`, and
  keeps a history.
- **Start menu right-click:** right-clicking a program shows the Windows 7 menu: Pin to Start Menu,
  Run as administrator (pkexec), Open file location, Pin to Taskbar, Uninstall (Programs and
  Features). The same in the pinned list, recent programs, All Programs and search.
- **Details:** a cmd-style *Command Prompt* (`C:\Windows\system32\cmd.exe`), the Recycle Bin on the
  desktop, the Windows key opens the Start menu, Games in the Start menu, Win+Tab = Flip 3D,
  Alt+Tab = Aero thumbnails, Windows 7 animation speed. If your account has no picture it gets one, as
  in Windows 7 (Plasma's sunflower avatar). Developer tools that other packages pull in (Qt Designer,
  CMake GUI and the like) stay out of the Start menu and its search.

### Desktop profiles

The **Daily** profile enables file content indexing. **Light** disables Baloo indexing and the
Discover notifier at the next login.

Open **Explorer → Control Panel → System and Security → Win7Nux** or launch **Win7Nux** from Start.
Gadget backups restore settings into existing gadgets of the same type, matched by instance order.

### Games

Win7Nux does not touch games. Full screen games may tear (lowest latency, VRR friendly). The Aero
effects only work on desktop windows.

### Updates take care of themselves

- After a KDE or Qt upgrade, pacman finishes and queues the Aero rebuild. Select **Plasma**
  at login while a compatible Aero build is pending. The maintenance timer retries that build.
- A Qt-only upgrade also restores the distribution's Plasma files for the installed package
  version. Reinstalling the same package versions can restore the cached Aero build.
- `win7nux rollback` restores the previous Aero build if it matches the installed KDE and Qt versions.
  WSL and `--addons` restore the previous Run7 and gadget packages.
- On a managed headless WSL installation, the next RDP session starts stock Plasma with its own
  desktop settings while Aero is pending. Check readiness with `win7nux status`.

### Commands

| Command | What it does |
| --- | --- |
| `win7nux status` | versions and the last build result |
| `win7nux repair` | writes the Windows 7 settings again |
| `win7nux rebuild` | rebuilds AeroThemePlasma from the latest sources |
| `win7nux update` | updates Win7Nux and AeroThemePlasma |
| `win7nux update --addons` | updates Run7 and the desktop gadgets |
| `win7nux fonts [DIR]` | installs Segoe UI from a folder or a Windows partition |
| `win7nux waterfox` | puts Waterfox in the Aero frame with the old Chrome look (Geckium) |
| `win7nux waterfox --undo` | takes Waterfox out of the Aero frame (`repair` and `update` leave it out) |
| `win7nux rollback [--addons]` | restores the previous compatible Aero build or addon packages |
| `win7nux mpv import [FILE]` | Imports classic WMP controls from a local Windows resource file. Use `win7nux mpv off` to disable the theme. |
| `win7nux daily` | Checks everyday apps, file associations and disk space. Use `win7nux daily install files media desktop` for the core applications. |
| `win7nux profile daily\|light` | applies the Daily or Light profile |
| `win7nux widgets export\|import FILE` | saves or applies Win7Nux gadget settings |
| `win7nux uninstall` | removes everything and restores your previous settings |

Installer options include `--sddm`, `--waterfox`, `--profile=light`, `--no-plymouth`,
`--no-gtk`, `--no-ms-fonts`, `--addons` and `--reboot`.

`curl -fsSL https://raw.githubusercontent.com/BuggingDev/Win7Nux/main/install.sh | bash -s -- --no-plymouth`

See [release verification](docs/release-checks.md) for automated and hardware checks.

### Uninstall

```sh
win7nux uninstall
```

Your previous KDE/GTK settings (`~/.local/state/win7nux/backup-original`), login manager, login screen
theme and boot screen come back. If the installer removed Dolphin, it is installed again. Copied
Windows fonts stay in `/usr/local/share/fonts/win7nux`.

---

## How it works

| Piece | Where |
| --- | --- |
| Sources, builds, staging | `/var/lib/win7nux` (root only) |
| Build log | `/var/log/win7nux/build.log` |
| Scripts | `/usr/local/lib/win7nux`, command `/usr/local/bin/win7nux` |
| pacman hooks | `/etc/pacman.d/hooks/10-win7nux-guard.hook`, `80-win7nux-hidden-apps.hook`, `90-win7nux-rebuild.hook` |
| Hidden developer tools | copies of their menu entries with `NoDisplay=true` in `/usr/local/share/applications` (list: `config/hidden-apps.txt`) |
| Retry timer | `win7nux-heal.timer` (does nothing unless a rebuild is pending) |
| Task Manager | `/usr/local/bin/taskmgr` (TuxManager7), settings in `~/.config/TuxManager7` |
| Run7 | `/usr/local/bin/run7`, starts via `/etc/xdg/autostart/run7.desktop` |
| Explorer | `/usr/local/bin/explorer` (Linux Explorer fork), its library `/usr/lib/libAeroQt.so*` (libAeroQt) |

Every AeroThemePlasma component is compiled into a staging directory and copied into `/` with rsync,
which replaces files by renaming, so a running KWin or Plasma never sees a half-written library.
AeroThemePlasma replaces the files of the `libplasma` package; the hook puts them back after every
`libplasma` update, and `win7nux uninstall` reinstalls the stock package.

On top of upstream, Win7Nux changes two files of the Seven Start menu in its staging copy: it declares
itself an application launcher (so Plasma's Windows key shortcut opens it) and shows Games in the right
column, as Windows 7 Ultimate does. Its "Task Manager" entries (Start button, taskbar, Ctrl+Alt+Del)
start TuxManager7 instead of ksysguard, which Plasma 6 no longer has. Its "Computer" entry opens
Explorer on the Computer page instead of the file manager at `/`. The patches in `config/sevenstart`
are applied to it as well: the recent programs list shows each program once and leaves pinned
programs out, as Windows 7 does. Each run patches the upstream files again, so a changed patch
replaces the old one, and a patch that no longer fits is skipped and logged.

The desktop's settings (Personalize) get a Desktop Gadgets page (`config/desktopcontainment`): its
patch adds the category to the desktop applet in the staging copy, and the page is copied there on
every run. If the patch no longer fits, Personalize stays as it was and the build log says so.

The volume flyout is Win7Nux's own (`config/volume`), put into AeroThemePlasma's Sound Mixer applet in
place of its flyout. It uses the applet's Windows 7 artwork, plasma-pa and Plasma's task manager
model. PipeWire keeps a stream only while it plays and pipewire-pulse lists only the event sounds as
remembered, so the flyout remembers each application it has seen play (names, icon, volume, mute) in
`~/.config/win7nux-volumerc` and lists it while the task manager shows a window of it. The system
tray, patched in its staging copy, draws no "Mixer" link and no pin under this flyout. The Volume
Mixer window loses its microphone column, as Windows 7's has none. If a new
AeroThemePlasma changes the applet so that the patch no longer fits, its own flyout stays and the
build log says so.

TuxManager7 is built the same way, with qmake, into `/usr/local/bin/taskmgr`, with its menu entry and
the Ctrl+Shift+Esc shortcut. It only links Qt, so it keeps working across KDE updates; if it cannot be
built, the desktop is still installed and the retry timer builds it later.

libAeroQt and Explorer are built after it with CMake: libAeroQt into `/usr`, because Arch's loader does
not search `/usr/local/lib`, and Explorer into `/usr/local`. Win7Nux makes Explorer the program that
opens folders and gives it Win+E. Explorer's D-Bus service for `org.freedesktop.FileManager1` (the
"Open containing folder" of other programs) is in `/usr/local/share/dbus-1/services`. That folder
comes before Dolphin's on the bus's search path. Once Explorer runs, the installer removes Dolphin and
its plugins with `pacman -Rn`, which leaves their dependencies alone, because Explorer is not a pacman
package and pacman would count the KDE libraries it uses as orphans. The removed packages are listed in
`/var/lib/win7nux/state/dolphin-removed` for uninstall. If another package needs Dolphin, it stays,
hidden from the Start menu. Like
TuxManager7, these are programs the desktop works without: if they cannot be built, the retry timer
builds them later.

## Credits

- [AeroThemePlasma](https://gitgud.io/aeroshell/atp/aerothemeplasma): wackyideas and the AeroShell
  contributors. All of the Windows 7 look comes from their work.
- [PlymouthVista](https://github.com/furkrn/PlymouthVista): furkrn
- [Tux Manager](https://github.com/benapetr/TuxManager): Petr Bena and contributors (GPL-3.0-or-later),
  the base of [TuxManager7](https://github.com/BuggingDev/TuxManager7)
- [linux-explorer](https://github.com/actuallyaridan/linux-explorer): actuallyaridan (GPL-3.0), the base
  of the [Linux Explorer fork](https://github.com/BuggingDev/linux-explorer)
- [libAeroQt](https://gitgud.io/atmk/libaero-qt): atmk (AGPL-3.0)
- [Windows-7-Better](https://gitgud.io/Gamer95875/Windows-7-Better): Gamer95875
- [Selawik](https://github.com/microsoft/Selawik): Microsoft (SIL OFL), fallback when Segoe UI is missing

Win7Nux is not affiliated with or endorsed by Microsoft. Windows and Windows 7 are trademarks of
Microsoft Corporation.
