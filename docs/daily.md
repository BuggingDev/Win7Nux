# Win7Nux ile günlük kullanım

Win7Nux Merkezi’ndeki **Uygulamaları denetle** düğmesi veya `win7nux daily` kurulu paketleri, temel dosyaların hangi uygulamayla açıldığını ve boş alanı gösterir. Bu denetim ayar değiştirmez. Bir grubun kurulu olması donanımın veya yedeklerin çalıştığını doğrulamaz.

## Kurulum

`win7nux daily install` dosya, medya ve masaüstü araçlarını seçer. Aşağıdaki örnekle ofis ve yedekleme de eklenebilir.

```sh
win7nux daily install files media desktop office backup
```

Fiziksel bilgisayarda gerekirse `win7nux daily install devices print` çalıştır. Kurucu Arch'ın tam güncellemesini de içeren pacman işlemini onaya sunar. Açık belgeleri kaydet, paket değişikliklerini oku. Hizmetlerin durumunu, varsayılan uygulamaları ve yedek hedefini kendiliğinden değiştirmez. Yeni uygulamalar eklenince sistemin otomatik dosya eşleştirmeleri değişebilir.

| Grup | Kapsam | Kullanım testi |
|---|---|---|
| files | Ark, 7-Zip, RAR, SMB, KIO, Filelight, Baloo | Explorer’da iki sekme arasında klasör kopyala, arşivi aç, dosyayı çöpten geri al. SMB için `smb://sunucu/paylasim` kullan. |
| media | Gwenview, Okular, mpv, PDF ve video küçük resimleri | JPEG, PDF, altyazılı video ve kulaklık çıkışını dene. |
| desktop | Kate, KCalc, Spectacle, sistem izleyici, KDE portalı | Ekran görüntüsü al. Tarayıcıda mikrofon, kamera ve tek pencere paylaşımını dene. |
| office | LibreOffice, emoji yazı tipi | Kendi DOCX, XLSX ve PPTX belgelerini kopyaları üzerinde düzenle. PDF çıktısında sayfa sonlarını, formülleri ve yazı tiplerini kontrol et. VBA ve eklentileri ayrıca doğrula. |
| backup | Kup, bup, rsync | Sistem Ayarları’nda ayrı bir diske sürümlü yedek planı kur. Bir dosyayı başka klasöre geri alıp özgün dosyayla karşılaştır. |
| devices | Ağ, ses, güç, Bluetooth, KDE Connect, firmware ve disk araçları | Uyku sonrası Wi-Fi, kulaklık, USB, ikinci ekran, dokunmatik yüzey ve parlaklığı dene. |
| print | CUPS, yazıcı yönetimi, SANE, Skanpage | Bir Türkçe PDF yazdır ve tarat. |

## Explorer ve arama

- Win+E ile Explorer, Ctrl+T ile yeni sekme, Ctrl+Shift+T ile kapatılan sekme açılır. Ctrl+Shift+C seçimin yolunu kopyalar.
- Alt+P önizlemeyi açar. Yerel metinler salt okunur gösterilir. İlk 64 KiB sonrasını okumak için dosyayı Kate ile aç.
- `win7nux profile daily` dosya içeriği indekslemeyi açar. `win7nux profile light` kapatır ve güncelleme bildirimlerini azaltır. Hassas dizinleri ve büyük derleme ağaçlarını Sistem Ayarları’ndaki Dosya Arama bölümünden dışla.
- Varsayılanları Sistem Ayarları’ndaki Dosya İlişkileri bölümünden düzenle. Explorer açılmıyorsa kurulumda `--keep-dolphin` ile tutulan Dolphin geçici dosya yöneticisi olabilir.

## Ana sisteme geçmeden önce

WSL, gerçek bilgisayarın GPU sürücüsü, HDR, VRR, pil tüketimi, uyku, parmak izi ve Secure Boot davranışını ölçmez. Ayrı diskte veya mevcut sistemi koruyan bir kurulumda bunları sınamak gerekir. Windows ile paylaşılan NTFS birimi hazırda bekletilmişse yazmaya zorlama.

Önce zorunlu uygulamaların listesini çıkar. Kurumsal VPN, e-imza, Adobe uygulamaları, OneDrive çevrimdışı dosyaları, Microsoft Office makroları ve hile önlemeli oyunlar için kendi hesabınla gerçek iş akışını doğrula. Doğrulanmamış zorunlu uygulamalar varsa çalışan Windows kurulumunu koru.

Aero güncellemesinden sonra oturum açılmazsa standart Plasma oturumunu dene. `win7nux status` ve `win7nux log` ile durumu incele. Uyumlu önceki derleme varsa `win7nux rollback --aero` veya `win7nux rollback --addons` kullan. Bu işlemler kişisel belgeleri geri getirmez. Disk şifreleme kurtarma anahtarını, çevrimdışı yedeği ve kurulum USB’sini ayrı yerde tut.

## MPV

`win7nux mpv import` WSL'de Windows'un klasik Media Player görsellerini arar. Doğrudan Linux kurulumunda kendi Windows bölümünden `win7nux mpv import /yol/wmploc.DLL.mun` kullan. Aktarıcı Python ve Pillow ile yalnızca görüntü kaynaklarını okur. Windows bileşenlerini çalıştırmaz. Görseller kullanıcıya özel MPV yapılandırmasında `win7nux/` altında kalır. Uyumsuz kaynak dosyasında aktarım durur.

`win7nux mpv on` temayı açar. Özgün kaynaklar aktarılmadıysa çizimli Aero görünümü kullanılır. `win7nux mpv off` yalnızca Win7Nux'un eklediği bağlantıyı kaldırır. `win7nux mpv status` bağlantıyı kontrol eder. Değişiklikler yeni MPV pencerelerinde geçerlidir. MPV betikleri ve ekran kontrolleri açık olmalıdır.

Özgün WMP kaynaklarını daha önce aktardıysan animasyon karelerini üretmek için aynı aktarım komutunu bir kez daha çalıştır. Oynatma çubuğu fare hareketiyle görünür. WMP kontrolleri fare 800 ms hareketsiz kalınca 120 ms içinde gizlenir. Düğmeyi basılı tutarken veya sürüklerken açık kalır. Düğmeye basıp dışarıda bırakırsan işlem iptal edilir. Önceki ve sonraki düğmelerine kısa tıklama parça değiştirir. Sarılabilen kayıtlarda bir saniye basılı tutmak geri veya ileri sarar.

[MPV üzerinde kaydedilen geçişler](../screenshots/mpv-motion.mp4)

| Tuş | İşlev |
|---|---|
| Ctrl+O | Dosya aç (Zenity) |
| Ctrl+P veya Boşluk | Oynat veya duraklat |
| Ctrl+S | Duraklat ve sarılabilir kayıtta başa dön |
| Ctrl+B / Ctrl+F | Önceki / sonraki |
| Ctrl+L veya sağ üst düğme | MPV çalma listesi |
| Ctrl+H / Ctrl+T | Karıştır / listeyi tekrarla |
| F7 / F8 / F9 | Sessiz / sesi azalt / artır |
| Ctrl+Shift+C | Altyazıyı göster veya gizle |
| Ctrl+Shift+S / G / F | Yavaş / normal / hızlı |
| Alt+Enter | Tam ekran |

Görünüm WMP 12'nin Şimdi Yürütülüyor ekranını temel alır. Pencere çerçevesini masaüstü yönetir. Kitaplık, CD yazma ve cihaz eşitleme bu temaya dahil değildir.
