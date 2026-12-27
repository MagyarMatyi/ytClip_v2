<p align="center"><img src="res/icon.png" width="96" alt="YtClip"></p>

# YtClip

YouTube-videóból **csak egy klipet** tölt le: beilleszted a linket, megadod a kezdő és a záró időt, kész.
Natív Windows-program (tiszta C, Win32), a [yt-dlp](https://github.com/yt-dlp/yt-dlp) és az [FFmpeg](https://ffmpeg.org/) felett.

## Telepítés (Windows 10/11, 64 bit)

1. Töltsd le a `ytclip-setup.exe`-t a [Releases](../../releases) oldalról.
2. Indítsd el, kattints a **Telepítés** gombra (kb. 230 MB töltődik le).
3. Indítsd a **YtClip**-et a Start menüből vagy az asztalról.

- A telepítő nem kér rendszergazdai jogot, a `%LOCALAPPDATA%\Programs\YtClip` mappába települ.
- A yt-dlp és az FFmpeg a program saját `bin` mappájába kerül (nem a Letöltésekbe), SHA-256 ellenőrzéssel.
- Csendes telepítés: `ytclip-setup.exe /S`
- Eltávolítás: *Beállítások > Alkalmazások > YtClip*.

## Használat

Illeszd be a linket, add meg a kezdetet és a véget (`MM:SS` vagy `HH:MM:SS`), válaszd ki a célmappát, majd **Letöltés**.
Ha a letöltés hirtelen elromlik (a YouTube gyakran változik), nyomd meg a **yt-dlp frissítése** gombot.

## Fordítás

```sh
make        # MinGW-w64 kell -> build/ytclip.exe és dist/ytclip-setup.exe
```

Részletek az angol [README](README.md)-ben. Licenc: MIT.

> Figyelem: a YouTube-tartalom letöltése sértheti a YouTube szolgáltatási feltételeit és a szerzői jogot.
> Csak olyan tartalomhoz használd, amihez van jogod.
