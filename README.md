# Bofi

**Bofi is a [Rofi](https://github.com/davatorium/rofi) clone with a few tweaks.**

It is a small Start menu for LXQt on X11, made for an Atom netbook. It copies the
feel of a themed Rofi app launcher, but it was written from scratch in Qt 6 and
contains no Rofi code. Bofi is not affiliated with or endorsed by the Rofi project.
If you want a full window switcher, launcher and dmenu replacement, use Rofi.

## The tweaks

- The mouse wheel scrolls the list instead of moving the selection.
- No row is selected until you press an arrow key.
- A single click launches.
- Opens with a short list of shortcuts. **Apps** shows everything, **Power** shows
  lock, sleep, log out, restart and shut down.
- Search covers all installed apps and settings pages, including their real names,
  descriptions and keywords.
- Full screen height, with your name and picture at the top.
- `bofi --brightness` opens a small backlight slider (uses logind, no root needed).

## Build

On Debian:

```sh
sudo apt install g++ make pkgconf qt6-base-dev
make
sudo make install
```

Then bind `bofi` to a key or panel button. Running it again while it is open closes it.

## Configure

| What | Where |
|---|---|
| Apps to leave off the shortcut list (one `.desktop` file name per line) | `~/.config/bofi/hidden`, or `/etc/bofi/hidden` |
| Your picture | `~/.face`, `~/.face.icon`, or the AccountsService icon |
| Your display name | the full name field of your user account |
| Icon theme override | `BOFI_ICON_THEME=Papirus-Dark bofi` |

Colors and sizes are in the source.

## Limits

- Power actions call `lxqt-leave` and `xdg-screensaver`, and terminal apps open in
  `qterminal`.
- X11 only.
- Only tested on Debian 13 with LXQt.

## License

GPL-3.0, so copies and changes you share must stay open under the same license.
See [LICENSE](LICENSE). Early copies fetched while Bofi was MIT-licensed stay MIT.
