<p align="center">
  <img src="icon.jpg" width="128" alt="NinComX">
</p>

<h1 align="center">NinComX</h1>

<p align="center">
  Offline comic, manga &amp; book reader for Nintendo Switch homebrew
</p>

<p align="center">
  <a href="../../releases/latest"><img src="https://img.shields.io/github/v/release/haizenc/NinComX?label=download&color=ff6b4a" alt="release"></a>
  <a href="../../actions/workflows/build.yml"><img src="https://github.com/haizenc/NinComX/actions/workflows/build.yml/badge.svg" alt="build"></a>
  <img src="https://img.shields.io/badge/platform-Nintendo%20Switch-e60012" alt="platform">
  <img src="https://img.shields.io/badge/license-MIT-blue" alt="license">
</p>

<p align="center">
  <img src="docs/screenshots/01-home.jpg" width="49%">
  <img src="docs/screenshots/03-panel.jpg" width="49%">
</p>

Reads comics and books straight from the SD card — no internet, accounts or servers. Built for handheld
play: portrait mode, pages that follow your finger, large controls, and everything works with
both the touch screen and the Joy-Cons.

The interface is available in English and Russian: it follows the console's system language, or
pick one in Settings → Display & theme → Language.

## Features

**Formats**
- CBZ / ZIP, CBR / RAR (including RAR5 and solid archives), CB7 / 7Z, CBT / TAR
- Folders of images: JPG, PNG, WEBP, GIF
- Series with volumes: series folder → volume folders → chapters

**Reading**
- Fit page, fit width, or continuous strip (webtoon)
- Right-to-left (manga) or left-to-right (comics), remembered per series
- Animated swipe, pinch and right-stick zoom, double tap
- Portrait mode (Y button) and one-handed controls
- Double-page spreads in portrait: rotate the screen or show them half by half
- Two pages side by side in landscape (right to left for manga), cover on its own
- Panel by panel: panels are found on the page and shown one at a time, the rest dimmed
- Auto page turn, or a steady scroll in strip mode
- Save a page, or the current panel, as a JPEG (downloadable from the Wi-Fi page)
- Optional vibration on page turns, with several patterns to choose from
- Automatic margin trimming, background matched to the page edges
- Brightness, contrast and sharpness; night mode with a warm tint — adjusted over the page,
  so you see the result at once
- Clean downscaling without moiré on screentones
- Reader panel: page thumbnails, slider, bookmarks, time left in the chapter, clock and battery
- Remembers the page, zoom and position on it; continues with the next chapter

**Books**
- EPUB, FB2, FB2.ZIP and TXT (UTF-8 or Windows-1251), in a separate library tab
- Proper typesetting: justified text, Russian and English hyphenation, italics and bold,
  headings, poems, epigraphs and pictures from the book
- Six built-in typefaces with Cyrillic (PT Serif, PT Sans, Spectral, Old Standard, IBM Plex Serif,
  Fira Sans), plus your own `.ttf` / `.otf` fonts from `switch/nincomx/fonts/`
- Adjustable size, line spacing, margins and paragraph style
- Fifteen page colours, from white and cream to slate and OLED black, a custom colour,
  an optional paper texture and the night mode tint
- Layout presets: day, evening, night, large print, and your own
- Dictionary: hold a word (or pick it with the D-pad) to see it in your StarDict dictionaries
- Auto page turn with an adjustable interval
- Table of contents, footnotes in a pop-up, slider through the whole book
- Bookmarks with a ribbon on the page, and full-text search through the whole book
  (case and ё/е insensitive) with the hit marked on the page
- Time left to the end of the chapter and of the book, from your own reading speed
- Settings right over the page: font, size, spacing, margins, page colour and night mode change
  while you watch the text reflow — no need to leave the book
- Remembers the exact paragraph, even after changing the font or rotating the screen

**Library**
- A home tab: continue the comic and the book you are reading, today's goal, the week,
  and what was added lately
- "Continue reading", covers, progress per series and chapter
- Search, sorting, filter by not started / reading / finished
- Favourites and your own tags for comic series
- Book series from FB2 and EPUB metadata, sorted in order; shelves: reading, want to read, finished
- Rename, mark as unread, delete from the SD card
- Reading statistics for the last two weeks, separately for comics and books;
  a daily page goal and the number of days in a row
- Five looks for the library (below), 4 colour themes, English and Russian interface

**Looks** — the home, comics and books tabs can be drawn in five ways; the reading screens stay the same.
Pick one in Settings → Display & theme → *Look*, or from the − menu.
- *Classic* — covers in a grid
- *Shelf* — comics stand face out on wooden shelves, books show their spines in the colours of their covers
- *Cinema* — a wide picture and rows of covers that open in place
- *Metro* — every series or author is a line, chapters and books are the stations
- *Quest* — an old role-playing game: you are the hero, comics are the inventory

<p align="center">
  <img src="docs/screenshots/15-shelf-home.jpg" width="49%">
  <img src="docs/screenshots/16-shelf-books.jpg" width="49%">
  <img src="docs/screenshots/17-cinema-home.jpg" width="49%">
  <img src="docs/screenshots/18-cinema-comics.jpg" width="49%">
  <img src="docs/screenshots/19-metro-home.jpg" width="49%">
  <img src="docs/screenshots/20-metro-books.jpg" width="49%">
  <img src="docs/screenshots/21-quest-home.jpg" width="49%">
  <img src="docs/screenshots/22-quest-comics.jpg" width="49%">
</p>

The looks are drawn in landscape; in portrait the library keeps the classic layout in their colours.

**Wi-Fi upload** — open the address shown on the console in any browser and drop files or whole
folders. Non-Latin file names are kept. The same page lists everything on the memory card
(download a file back, rename or delete it), takes StarDict dictionaries, and downloads or
restores a backup of your progress, bookmarks and settings.

**Updates** — menu → *Check for updates* downloads the latest release from GitHub and replaces
the NRO in place; restart the app to open the new version.

<p align="center">
  <img src="docs/screenshots/04-series.jpg" width="32%">
  <img src="docs/screenshots/05-settings.jpg" width="32%">
  <img src="docs/screenshots/06-stats.jpg" width="32%">
</p>
<p align="center">
  <img src="docs/screenshots/09-books.jpg" width="32%">
  <img src="docs/screenshots/10-book-page.jpg" width="32%">
  <img src="docs/screenshots/11-book-panel.jpg" width="32%">
</p>
<p align="center">
  <img src="docs/screenshots/12-book-spectral.jpg" width="49%">
  <img src="docs/screenshots/13-book-search.jpg" width="49%">
</p>
<p align="center">
  <img src="docs/screenshots/14-book-quick-settings.jpg" width="49%">
</p>
<p align="center">
  <img src="docs/screenshots/02-reader.jpg" width="32%">
  <img src="docs/screenshots/07-upload.jpg" width="32%">
  <img src="docs/screenshots/08-home-paper.jpg" width="32%">
</p>

## Installation

1. You need a console running [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) with the Homebrew Menu.
2. Download `nincomx.nro` from the [latest release](../../releases/latest) and put it in `switch/` on the SD card.
3. Copy your comics to `comics/` on the SD card (or upload them over Wi-Fi from the app):

   ```
   comics/
   ├── Series name/
   │   ├── Chapter 1.cbz
   │   └── Chapter 2.cbr
   ├── Another series/
   │   ├── Volume 1/
   │   │   └── Chapter 1.cbz
   │   └── Volume 2/
   └── Standalone volume.cbz
   ```

4. Books go to `books/` on the SD card (subfolders are fine): `.epub`, `.fb2`, `.fb2.zip`, `.txt`.
   Switch between Comics and Books with L / R on the home screen.

Progress, bookmarks and settings are stored in `switch/nincomx/state.json`, the cover cache in
`switch/nincomx/thumbs/`.

### Home screen icon

To launch the app like a game, create a forwarder, for example with
[switch-nsp-forwarder](https://github.com/TooTallNate/switch-nsp-forwarder) right on the console.
Pick `switch/nincomx.nro` and install the resulting NSP with DBI or Goldleaf (sigpatches are
required). To update the app later, use *Check for updates* in the menu or replace `nincomx.nro`.

### Dictionaries

Put StarDict dictionaries (`.ifo` + `.idx` + `.dict` or `.dict.dz`) into `switch/nincomx/dict/`,
or drop them on the Wi-Fi page (single files, `.zip` or `.tar.gz` / `.tar.bz2` archives).
In a book, hold a word, or choose *Dictionary* in the panel and pick a word with the D-pad.

### Your own fonts

Put `.ttf` or `.otf` files into `switch/nincomx/fonts/`. Files of one family are grouped by name:
`Literata-Regular.ttf`, `Literata-Bold.ttf`, `Literata-Italic.ttf`, `Literata-BoldItalic.ttf`.
Static fonts work best; for a variable font only its default style is used.

## Controls

| Where | Button | Action |
|---|---|---|
| Library | A / B | open / back |
| | L / R | Home / Comics / Books |
| | D-pad / touch | choose a title; the first tap selects, the second one opens (all looks but Classic) |
| | − | menu: all chapters, search, sort, filter, look, statistics, updates, Wi-Fi, rename, delete |
| | X | settings |
| | Y | rotate the screen |
| | + | exit |
| Series | L / R | volumes |
| | X | mark as read |
| | − | delete chapter |
| Reader | ← → / L R / swipe | turn pages |
| | A or tap in the middle | panel |
| | X | mode: fit page / fit width / strip |
| | − | reading direction |
| | right stick | zoom, press to reset |
| Panel | ↓, then ← → and A | quick buttons (crop, night, direction, mode, bookmark, panels, save, rotate) |
| | − | image settings over the page, auto page turn, two pages side by side |
| Book | ← → / L R / swipe / tap the edges | turn pages |
| | A or tap in the middle | panel: contents, bookmark, font size, typeface, page colour, dictionary |
| | hold a word | look it up in the dictionaries |
| | X | contents, bookmarks and search (L / R switch tabs) |
| | press the right stick | add or remove a bookmark |
| | − | book settings over the page (X inside: all settings) |
| | tap a footnote mark | show the note |

## Building

You need [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the Switch component.

```sh
dkp-pacman -S switch-sdl2 switch-sdl2_image switch-libarchive switch-curl
make
```

The output is `nincomx.nro`. Every commit is built by GitHub Actions; pushing a `v*` tag attaches
the file to a release automatically.

## Credits

- [libnx](https://github.com/switchbrew/libnx) and [devkitPro](https://devkitpro.org)
- [SDL2](https://www.libsdl.org) and SDL2_image (zlib)
- [libarchive](https://www.libarchive.org) (BSD) — CBR, 7Z, TAR
- [libcurl](https://curl.se) (curl license) — in-app update
- [stb_truetype and stb_image_write](https://github.com/nothings/stb) (public domain / MIT)
- [nlohmann/json](https://github.com/nlohmann/json) (MIT)
- Book fonts, all under the SIL Open Font License (see `assets/fonts/*/OFL.txt`):
  [PT Serif and PT Sans](https://fonts.google.com/specimen/PT+Serif) by ParaType,
  [Spectral](https://fonts.google.com/specimen/Spectral) by Production Type,
  [Old Standard TT](https://fonts.google.com/specimen/Old+Standard+TT) by Alexey Kryukov,
  [IBM Plex Serif](https://fonts.google.com/specimen/IBM+Plex+Serif) by IBM,
  [Fira Sans](https://fonts.google.com/specimen/Fira+Sans) by Carrois Apostrophe
- Hyphenation patterns from [hyph-utf8](https://www.hyphenation.org/tex): Russian by Alexander I. Lebedev (LPPL), US English by Gerard D.C. Kuiken (see `ext/hyph/patterns.inc`)
- Fonts of the looks, SIL Open Font License (see `assets/fonts/ui/OFL.txt`): Manrope, Oswald, Onest,
  Golos Text, Handjet and Press Start 2P
- The Nintendo Switch system font for the other interface text

## License

[MIT](LICENSE)
