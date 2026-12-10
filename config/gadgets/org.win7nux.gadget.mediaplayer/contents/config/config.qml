// SPDX-License-Identifier: MIT
import QtQuick
import org.kde.plasma.configuration

// The settings: opened by the wrench on the gadget's strip, or Options in its menu
ConfigModel {
    ConfigCategory {
        name: i18n("Appearance")
        icon: "preferences-desktop-theme"
        source: "ConfigAppearance.qml"
    }
    ConfigCategory {
        name: i18n("Bar")
        icon: "view-statistics"
        source: "ConfigBar.qml"
    }
    ConfigCategory {
        name: i18n("Lyrics")
        icon: "view-media-lyrics"
        source: "ConfigLyrics.qml"
    }
    ConfigCategory {
        name: i18n("Behaviour")
        icon: "configure"
        source: "ConfigBehaviour.qml"
    }
    ConfigCategory {
        name: i18n("Custom CSS")
        icon: "document-edit"
        source: "ConfigCss.qml"
    }
}
