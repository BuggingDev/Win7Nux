# Kendi widget'ınızı yazın

Depo dizininde Python 3 ile bir widget oluşturun.

    python3 tools/widget.py new focus-timer "Odak Zamanlayıcısı"

Komut, düzenleyeceğiniz dosyanın yolunu gösterir. Arayüzü widget klasöründeki
`contents/ui/main.qml` dosyasına yazın. `GadgetFrame` boyutlandırma, taşıma, opaklık
ve seçenekler menüsünü sağlar. Şablonda örnek olarak metin ve vurgu rengi bulunur.
Yeni ayarları `contents/config/main.xml` içinde tanımlayın ve
`contents/ui/ConfigGeneral.qml` içinde aynı adla bir `cfg_` özelliğine bağlayın.

Arch ve CachyOS'ta `plasma-sdk` paketiyle pencere içinde önizleyin. Hazır olunca
kullanıcı hesabınıza kurun ve Plasma'nın **Pencere Öğesi Ekle** menüsünde adıyla arayın.

    python3 tools/widget.py preview focus-timer
    python3 tools/widget.py install focus-timer

Her iki komut da pakete Win7Nux çerçevesini ekler. `install` aynı kimliğe sahip bir
kullanıcı paketini günceller. Widget masaüstündeyse yeni kodu yüklemek
için widget'ı yeniden ekleyin veya Plasma oturumunu yeniden başlatın.

## Write a widget

Run these commands from the checkout. Preview requires the Plasma SDK on Arch or CachyOS.

    python3 tools/widget.py new focus-timer "Focus Timer"
    python3 tools/widget.py preview focus-timer
    python3 tools/widget.py install focus-timer

Edit the printed `contents/ui/main.qml` path. The starter includes a resizable Aero
frame, an editable message and an accent color. Declare new settings in
`contents/config/main.xml` and bind them to matching `cfg_` properties in
`contents/ui/ConfigGeneral.qml`. The tool copies the shared frame when preparing
the package. Add the installed widget by name from Plasma's **Add Widgets** menu.

See [KDE's Plasma widget guide](https://develop.kde.org/docs/plasma/widget/) for
the applet API and [testing options](https://develop.kde.org/docs/plasma/widget/testing/).
