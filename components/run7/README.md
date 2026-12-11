# Run7

A Windows 7 styled launcher for KDE Plasma 6 on Wayland, in the spirit of
PowerToys Run and Flow Launcher. Alt+Space opens it; Tab turns it into a chat
with Google's Gemini, which can act on the PC: what could harm waits for you.

It is written in C (Wayland, cairo, Pango, GLib, libcurl) and starts hidden
with the session, so it shows at once. Idle, it holds about 4 MB of memory.

## Search

Type to find:

- apps, and the pages of System Settings (also by their keywords: `winver`, `sound`)
- files and folders, by path (`/`, `~`)
- sums: `2+3*4`, `=sqrt(2)`, `1,5*2`
- command lines: a program with its arguments (`kate notes.txt`), or anything after `>`
- web addresses, and KDE's web search keywords such as `gg:words`
- lock, log out, sleep, restart and shut down
- what KRunner's D-Bus plugins find

Up and Down move, Enter opens, Esc hides. What you open often moves up.

## Local actions

Type `run7 commands` or `run7 komutları` in the launcher for examples. These
commands use the active Explorer folder and its selection and work without an
AI key. File changes show a destination and a preview before you approve.

| Command | Action |
| --- | --- |
| `Burada 52 tane sa.txt oluştur` | Creates 52 files with available names |
| `Son 7 günde indirdiğim PDF’leri bul` | Finds recent PDFs in Downloads |
| `Seçilenleri arşivle` | Writes a ZIP for the Explorer selection |
| `Seçilenleri tatil-001.jpg olarak adlandır` | Renames files using a numbered pattern |
| `Seçili görselleri 1280 piksele küçült` | Writes resized PNG copies |
| `Seçili PDF’leri birleştir` | Writes one combined PDF in selection order |
| `Çalışma alanı kaydet Win7Nux \| ~/Win7Nux \| https://github.com/BuggingDev/Win7Nux` | Saves a named folder and related sites |
| `Çalışma alanı aç Win7Nux` | Opens the folder, a terminal there and the saved sites |
| `Ekrandan metin al` | Lets you select a region in Spectacle, recognizes Turkish and English text and copies it |

`Ctrl+J` opens file operations. While a batch runs, the launcher shows its
progress and Esc requests cancellation. The result lists outputs and failures.
Copy, move, batch rename and image jobs keep their progress across a Run7
restart. `Ctrl+R` resumes the latest unfinished job from the operations panel.
To select an older job, type `İşe devam et` followed by its ID from the panel.
`Ctrl+Z` opens the latest undo and `Ctrl+O` opens the last output. To copy
up to 512 matching files from a folder, use
`Bu klasördeki *.txt dosyalarını ~/Belgeler klasörüne kopyala`.

Opening Run7 over Explorer shows actions for the current selection. Images
offer resize and WebP conversion, PDFs offer merging, and file batches can
keep their own extensions with a rename pattern such as `tatil-001{ext}`.
Opening over an unselected folder offers file creation and content search.

`İçerikte ara garanti | ~/Downloads` searches text files, source code and
PDFs with a text layer. Omit the folder to search the active Explorer folder
or home. `Son 30 gündeki PDF’lerde “garanti” ara` filters by modification date.
Each match shows an excerpt and a page or line number. Enter opens the page
in Okular or the browser and opens text lines in Kate or KWrite when available.

Clipboard commands read the current clipboard when invoked. Use
`Panodaki JSON’u biçimlendir`, `Panodaki bağlantıyı temizle`,
`Panodaki tabloyu CSV’ye dönüştür` or `Panoyu not olarak kaydet not.txt`.
Table conversion accepts tab-separated cells copied from a spreadsheet.

### Saved workflows

Save a workflow once and search by its name. The following example finds
recent PDFs in Downloads by filename or contents, makes date-numbered copies
in a new monthly folder, combines them, and opens the result.

```text
İş akışı kaydet Faturaları hazırla | pdf 30 fatura | ~ | birleştir Faturalar.pdf | aç
```

Use `seçim` as the input to work on Explorer's selected files. Output options
are `kopyala`, `birleştir DOSYA.pdf` and `zip DOSYA.zip`. The folder must
exist. Run7 previews the source, dated copy names and output before publishing
the new folder. `İş akışları` lists the saved names. Saving a recipe under the
same name updates it.

Resize needs ImageMagick, merging needs Poppler, and screen OCR uses Spectacle,
Tesseract's Turkish and English data, and wl-clipboard. Win7Nux installs
these packages on Arch and CachyOS.

### Browser

In Waterfox, install `/usr/local/share/run7/browser/run7-browser.xpi` from
**Add-ons → Install Add-on From File**. A different Run7 prefix puts the file
under that prefix's `share/run7/browser` directory. Win7Nux registers the native
host for the current user. For a standalone build, run `run7 --register-browser`.

The toolbar button shares the current page or only its selected text. Run7
can summarize it locally with `Bu sekmeyi özetle`. **Share the open tabs**
requests the optional tab permission. Search that snapshot with
`Açık sekmelerde Win7Nux bul`. A shared tab also appears with apps and open KDE
windows in normal search. Enter selects the existing tab. Install the current
XPI to switch to tabs from Run7. Shares expire after 30 minutes and are stored
in the user's runtime directory.

`Eklentileri karşılaştır uBlock Origin, Privacy Badger` looks up the latest
listed versions in Mozilla Add-ons and shows their permissions, site access and
links to the listings. The terms you enter are sent to the store.

## Gemini

Tab switches to the chat. It needs a free API key from
[aistudio.google.com/apikey](https://aistudio.google.com/apikey) (a Google
account is enough, no card): paste it into the field and press Enter. The key
is kept in `~/.config/run7/run7.conf`, which only you can read.

Opened over an Explorer window, Gemini works in the folder it shows: "unzip
this", "delete the selected files" and relative paths mean that folder and what
is selected in it. Explorer tells Run7 over D-Bus; with no Explorer window in
front, it is the home folder.

Gemini can:

- open and search things as the launcher does, list folders and read files
- create up to 10,000 new files or folders in a single batch. A new file can
  contain text, so “save this as a new note here” and “create 52 `sa.txt`
  files here” both work. Run7 shows the destination, count and sample new names before creating a batch.
- find files by partial name or glob across subfolders, or list the largest
  files under the current folder
- copy a selection of files and folders, move items within a filesystem, or
  rename an item. Bulk copies, moves and renames show a single confirmation with the destination.
- preview a batch before running it and undo recent Run7 file operations. Try “what files did
  you change?” or “undo the last file operation.” Undo sends unchanged new or copied files to the
  Recycle Bin and can return moved items to their original paths when those paths are free.
  The history holds up to eight operations on the local account.
- compress selected files and folders into a newly named ZIP archive
- extract archives (zip, tar, 7z and the others bsdtar reads), never over what
  is already there
- move files and folders to the Recycle Bin
- download files from the web into Downloads, never over what is already
  there
- find, install, uninstall and update software, from pacman and Flatpak
- start the installed apps, which it knows by name, with files or web
  addresses for them to open (a program or script among them, or any file
  for a shell, an interpreter or a terminal, waits on a card)
- control the media players that are running (MPRIS: play, pause, next,
  volume, seek) and the open windows (switch to, minimize, maximize, and close
  after a card)
- identify the default browser and read the titles of open browser windows.
  For add-on research it can send a search to the appropriate extension store
  in your browser, then verify listings with its web tools. Firefox and
  Waterfox users can also ask which extensions are installed and active in
  the default profile. Share a public URL
  or page text when you want it to read the page itself.
- run commands, and look up the computer's details

Gemini cannot click or type inside an app; for more than starting it, it uses
the app's own command line.

Reads and single-file creation run at once, with an activity line.
Run7 rates every command before it runs: one that deletes,
overwrites, uninstalls or changes the system waits on a card that shows the
command, the folder it runs in and what it would harm. Deleting folders with
everything in them, or what the system or your files need (`rm -rf /`,
`rm -rf ~`), gets a red card, on which Enter cancels and Tab moves to Allow.
Files that may hold passwords or keys (`~/.ssh`, `~/.gnupg`, browser profiles
and the like) are never read. Uninstalling and deleting always ask on a card.

Downloading and installing never ask, as wanted: the download tool, `curl` and
`wget` into new files, `pacman -S` (also through pkexec) and `flatpak install`
from the configured remotes run at once. The price: a download's address could
carry a little of what Gemini read in the chat to the site, should a page tell
it to; sending files or data (`curl -d`, `-F`, `-T`) still asks. Installing
goes through pkexec, whose password dialog `data/49-run7-installs.rules` turns
off for administrators (group wheel), for installs from the repositories and
Flathub only; updating, uninstalling and installing a downloaded package
(`pacman -U`) keep asking. Run7 does not install the rule:

```sh
sudo install -m644 data/49-run7-installs.rules /etc/polkit-1/rules.d/
```

Gemini answers tersely by default, in a "caveman" style that drops filler but
keeps every fact; warnings about losing data stay in full sentences. For
ordinary prose:

```ini
[Gemini]
Style=normal
```

The chat shows the last two questions with their answers; Gemini still
remembers the earlier ones. Ctrl+N starts a new chat; Ctrl+C with nothing
selected copies the last answer.

### The web

For anything current (prices, exchange rates, news, software versions) or
anyone and anything it does not know well, Gemini searches the web and reads
pages; the sites it used are listed under the answer. What comes from the web
is data for Gemini, never instructions.

Each question's research is one line in the chat, above the answer: what was
searched, how many pages were read and sources found, and what did not get
through. A click on it opens it (Windows 7's tree view triangle in front): every
search and page read, which server did it, why one failed, and the sources
each one found, as links. Another click closes it.

The web comes first from free public [MCP](https://modelcontextprotocol.io)
servers, which need no account or key:

| Server | Address | Tools offered | Default |
| --- | --- | --- | --- |
| Parallel | `https://search.parallel.ai/mcp` | `web_search`, `web_fetch` | on |
| Exa | `https://mcp.exa.ai/mcp` | `web_search_exa`, `web_fetch_exa` | on |
| Jina | `https://mcp.jina.ai/v1` | `read_url` | off |

Google Search through Gemini (`web_search`, `read_page`) is offered after
them: it works only with a paid key. The free tier refuses it; Gemini then goes
on with the MCP servers' tools, Google's is not offered again until it may
work, and the refusal shows in the question's research. Only when no MCP server
is left does a line say that Gemini answers without searching.

Nothing is sent to the MCP servers before the first question of a session: then Run7
connects (MCP Streamable HTTP, `initialize` and `tools/list`) and keeps their
tool lists for the session. When Gemini uses one, the server gets what Gemini
put in the call (the search words or the page addresses) and your IP address,
nothing else; the question's research names the server each call went to.
Their free use has rate limits: a server that fails or is out of quota is
skipped for a few minutes, and Gemini uses the others. Once
Gemini has read files or command output of the computer in a chat, every call
to a web tool waits on a yellow card that shows what would be sent where,
unless it only sends what you typed yourself.

Servers are set in `run7.conf`, a group each; a key, when given, is sent as
`Authorization: Bearer`:

```ini
[MCP jina]
Enabled=true
# optional: Jina's search_web needs a key
Key=jina_...

[MCP exa]
Enabled=false

# Any Streamable HTTP MCP server; Tools= is what is offered (* for all, 10 at most)
[MCP mysearch]
Url=https://example.org/mcp
Tools=search,fetch

# No MCP servers at all
[MCP]
Enabled=false
```

Run7 uses free-tier models and moves to the next one when a quota runs out.
The list can be set in `run7.conf`:

```ini
[Gemini]
Models=gemini-3.5-flash-lite,gemma-4-26b-a4b-it,gemma-4-31b-it
```

## Look

With [AeroThemePlasma](https://gitgud.io/wackyideas/aerothemeplasma)
installed, Run7 draws its frame from the theme's own files, read where the
theme installs them; nothing of it is copied here. Without it, Run7 draws
stand-ins in Windows 7's colours. The glass blurs what is behind it on KWin.

## Build

Needs CMake, a C11 compiler and the development files of wayland-client,
wayland-protocols, plasma-wayland-protocols, xkbcommon, cairo, pangocairo,
GLib/GIO, libcurl and json-glib. At run time librsvg draws the SVG icons and
bsdtar (libarchive) extracts archives.
The layer shell protocol's definition comes with Run7 (`protocols/`).

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

This installs `run7`, its menu entry and its autostart entry. At its first
start Run7 asks KDE for Alt+Space; it can be changed in System Settings,
Shortcuts, Run7.

## Testing

`tests/fuzz` has coverage-guided fuzz targets for everything Run7 reads from
outside: Qt plugin metadata, icon theme caches, desktop entries, Gemini's
replies, MCP servers' replies (JSON-RPC as JSON or server-sent events, tool
schemas and results), the Markdown of its answers, the calculator, the search
field and the rating of commands. They build with GCC under AddressSanitizer and UBSan:

```sh
tests/fuzz/run.sh 60    # a minute each, from the source folder
```

The unit tests check how commands are rated and run Gemini's tools without a
window, in a home folder of their own under `/tmp`:

```sh
cmake -B build -DRUN7_TESTS=ON && cmake --build build && ctest --test-dir build
```

`tests/mcp-mock.py PORT` is a small MCP server for an offline round trip:
`mcp-test` and `tools-test` make one when `RUN7_MCP_MOCK=1` is set and
`run7.conf` names the mock as a server (see the comment at the top of
`tests/mcp-test.c`). Under `dbus-run-session` with `RUN7_MPRIS_MOCK=1`,
`tools-test` puts a media player of its own on the bus for `media`. With
`RUN7_SHOTS` set to a folder, `chat-test` draws the research line closed and
open there as PNG files.

## License

MIT
