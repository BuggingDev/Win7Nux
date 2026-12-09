// Win7Nux: Firefox defaults that make it fit the Windows 7 desktop.
// Default values only: whatever you change in Firefox (Settings, Customize,
// about:config) still wins. Installed into Firefox's default-preferences
// folder (/usr/lib/firefox/browser/defaults/preferences/), read at start.

// System title bar: the SMOD Aero frame of every other window instead of
// Firefox's own drawn title bar. Customize > "Title Bar" still switches it.
pref("browser.tabs.inTitlebar", 0);

// Always visible scrollbars with arrow buttons, as in Windows 7
pref("widget.gtk.overlay-scrollbars.enabled", false);
pref("widget.non-native-theme.scrollbar.style", 4);

// Light look, as in Windows 7 (a dark Firefox theme you pick still applies)
pref("ui.systemUsesDarkTheme", 0);
