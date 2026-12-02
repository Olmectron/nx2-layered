# nx2-layered

Runs a game you own on a **Nintendo Switch 2** in place of a title installed on it, through **kaiHEN's LayeredFS**. The game's own
code and files are put on the SD card as they are, and the console runs them in place of the installed title (the "donor"): no
port, nothing relinked or translated. The game runs with its own graphics driver, shaders and all.

> [!CAUTION]
> **Experimental software. Use it at your own risk.**
> This runs unofficial code on your console, and **it changes the saves of your installed games** (below). Games can crash or
> freeze, saved data can be lost or corrupted, files on your SD card can be damaged, and running homebrew at all can have
> consequences with the console's maker, a ban included. It is provided "as is", with no warranty of any kind. **The authors take
> no responsibility** for any damage or loss: to your console, your card, your data or your accounts. If that isn't acceptable to
> you, don't use it.

> [!WARNING]
> **Saves.** The console knows the game as the installed title it runs in place of. By default the game's saves stay on the SD
> card: it reads and writes them straight in its slot (`/nx2/<game>/save-lfs/`, or another of its 9 slots), and the installed
> title's own saves are never touched. That takes kaiHEN 20261201 or later with the modified HEN, and the service stand-in
> module; it isn't used for a 32-bit game. A card has no journal as the console's saves have: a game closed in the middle of a
> save can leave it half written.
>
> When that can't be used, or with Donor options' **Saves on the card** set to **No** (for a game that has trouble saving), the
> earlier way is used, which **moves your installed games' saves around**: each time a game starts in a title's place,
>
> 1. the title's saves (every user's) are copied to the card, and only if every copy is whole,
> 2. each one is **emptied** and given the game's own saves from the card (`/nx2/<game>/save-lfs/`, or another of its 9 slots);
> 3. the next start of any of these programs, or **Put back and restore saves**, copies the game's saves back to the card and
>    puts the title's own back.
>
> A copy of each title's saves is also kept the first time it is used (`/nx2/.donor-saves/<title>/`), and the one before the
> last as `<user>.prev`. Even so: **back up your saves before you use this** (with a save manager you trust). While a game is in a
> title's place, don't play that title as itself before putting everything back. Don't delete `/nx2/.layered` or
> `/nx2/.donor-saves/` by hand.

> [!IMPORTANT]
> **Use your own backups only.**
> This project contains no games, no keys and no Nintendo files, and it won't get them for you. It works only with dumps of games
> you own, made by you from your own console. Nothing leaves your computer or your card. Don't ask for game files here, and don't
> post them: such issues are closed.

## What you need

- A Switch 2 with **kaiHEN 20261201 or later and the modified HEN** attached to each release (a fork of kaiHEN's HEN, one build
  for the official 20261201 and one for Civ-Autoloader's 20261201.2; it replaces one file, `sd:/kaihen/bin/hen/main`). The
  compatibility of this version comes from both: 20261201 serves the title's `main.npdm` with the game's own header, and the
  modified HEN reads the game's files and mods where they are. An earlier kaiHEN (20261128.1 at least) still starts games the
  earlier way, with fewer of them running. And an **exFAT** SD card (a game's files are one file of several GB).
- On the PC: Python 3, **devkitPro** with **ounce-devkit** (libounce), and for a Switch game's NSP or game card dump (XCI) `pycryptodomex` and your
  console's keys (`~/.switch/prod.keys`); for a Switch 2 game's NUP `zstandard` and `lz4`. `python nx2layered.py setup` says what
  is missing.
- An installed title of the right kind to run the game in place of:

| The game | Runs in place of |
|---|---|
| A Switch game (it runs in the console's compatibility mode) | another 64-bit Switch game with no Switch 2 Edition |
| A native Switch 2 game | another native Switch 2 game |
| A Switch 2 Edition, or a Switch game whose update is made for Switch 2 | another Switch 2 Edition first, else any 64-bit Switch game |
| A 32-bit Switch game | another 32-bit Switch game of the same address space, or itself; with kaiHEN 20261201, else a 64-bit Switch game |

A 32-bit Switch game can run only in place of a 32-bit title: the process is made from the installed title's description, and a
64-bit one can't run 32-bit code (tried: the console closes the game with an error). With **kaiHEN 20261201** or later, the
launcher puts the title's own `main.npdm` in the game's code with the game's flags (32-bit, its address space), which 20261201
serves since its signed part and permissions are unchanged, so a 64-bit title becomes a possible donor too, after the 32-bit
ones (not yet tried on a console). Whether an installed title is 32 or 64-bit
is read on the console (its `main.npdm`, through kaiHEN), game cards included, and shown in the settings before a start. A title
whose description can't be read (its game card isn't in) is taken as 64-bit; a 32-bit game runs in place of one only when it is
chosen by hand, after a yellow note and then a red question.

## Use

**`python nx2layered.py`** opens a window: choose the game's dump (and its update, if you have it), the card (over FTP, or the
card in the PC), and press **Make and install**.

<p align="center"><img src="docs/window.png" alt="The nx2-layered window: the game, the card, and Make and install" width="680"></p>

The same from the command line:

```
python nx2layered.py make <game.nup | game folder | game.nsp | game.xci> [--update <update>] [--name <name>] --ftp <console ip:5000>
```

A game card's dump (XCI) with more than one game (a collection) is listed by `make`; choose one with `--program <title id>`, or
in the window's "Which game". A game's update on the same card is built in.

`make` takes the game's code and files from its dump (with its update built in, if given), builds its program, and with `--sd
<drive>` or `--ftp <host[:port]>` puts it on the card: `/switch/nx2-layered/<name>.nro` and `/nx2/<name>/` (`exefs/` and
`romfs.bin`). `install <name>` puts a made game on the card again. `remake [<name> ...]` makes the programs again from what
`make` left (no dump opened), and with `--sd` or `--ftp` puts only the programs on the card (the window's "Programs only, made
again"). Two more programs go with it, in the same folder of the
homebrew menu:

- **Donor options**: for each game, the title it runs in place of (*Automatic*, *the title it is opened over*, *at random*, or *one
  title* chosen from those of the right kind), its **save slot** (1 to 9), whether it may run in place of its own installed copy,
  **Whole RomFS**, its **mods** (below), whether its program shows its settings before it starts, and, as advanced options,
  the **name filter stand-in**, the **service stand-ins** and **saves on the card** (below).
- **Put back and restore saves**: puts back a game left in a title's place, that title's own mods and its own saves, with
  progress on screen. It can also put a title's saves back the way they were before any game ran in its place (after copying
  what it has now to `.donor-saves/<title>/before-restore/`; it asks first).

On the console, open the game's program from the homebrew menu (folder **nx2-layered**). Its settings show first: the title it
runs in place of, the save slot, and **"Don't show this again"** (then it starts at once; hold **B** while opening it to see them
again). **+** (or the Start button) starts it. If anything keeps it from starting (a file missing, no title of the right kind, a
title whose save is smaller than the game's asks for), the settings show again with the reason, whatever was checked. The rows
take taps too, where the system lets the program have the touch screen. While it puts things back and in place, a screen says
which step it is on and how many files it has moved so far.

If the title it runs in place of is on a game card that isn't in, everything is set up and a full screen asks for the card:
insert it, close the title from HOME, and open that game.

### A game's files

- **Whole RomFS** (each game's settings, **Yes** by default): the game's `romfs.bin` is served as its whole RomFS, in place of the
  title's own, which a game of more than about 10,000 files needs to start with its own files (stock kaiHEN lays a `romfs.bin`
  over the title's one file at a time, and runs a game of many files without them). This takes **kaiHEN 20261201** or later
  (its `romfs.replace`) or the nx2 fork; with an earlier kaiHEN the setting makes no difference either way.
- **Nothing of the files moved** (the nx2 fork of kaiHEN 20261201 only): its HEN reads a small file in the title's place,
  `nx2.ini`, that names where the game's `romfs.bin`, its layer, its `romfs/` and its mods' `romfs/` folders are (up to five
  folders). The launcher writes that file instead of moving them in, and Put back removes it; only the code (`exefs/`) is still
  moved (renamed). With another kaiHEN, or more folders than fit, the files are moved in as before. `paths=0` in the game's
  `donor.cfg` turns it off.
- **Mods**: each mod is a folder of `/nx2/<name>/mods/`: `romfs/` holds files laid over the game's own (the same paths as in
  the game; new files can be added too), `exefs/` code files in place of the game's (`main` and the like), and `about.txt`, if
  there, says what it is. The **Mods** row of the settings (and of Donor options) opens the list: each mod with its files, and
  A (or a tap) turns it on or off, saved at once. Those on are moved into the title's place when the game starts (renamed on the
  card: nothing is copied) and back into their folders when it is put back; `/nx2/<name>/mods-in.txt` records every move. Two
  mods with the same file can both be on: the list says which share files, and the one lower in it (by name) is used.
- **Loose files** in `/nx2/<name>/romfs/` go in with the game too, over its files, as before.
- **An update kept apart**: `install <name> --layer <update.romfs>` puts a second RomFS image beside the game's
  (`romfs.layer.bin`), laid over it with Whole RomFS (the modified kaiHEN only). Usually there is no need: with `--update`,
  `make` builds the update into the game's files.
- **RomFS images instead of a dump**: `install <name> --romfs-image <base.romfs> [--romfs-image <update.romfs>]` sends them as the
  game's files; given more than once they are combined into one, each over the ones before it.

### Saves

- **Saves on the card** (Donor options and the screen before a start; **Yes** by default for Switch games; it needs **Service stand-ins**, and is locked on No without it): the game reads and writes its saves straight in its
  slot on the card, through the service stand-in module, and the title's saves on the console are left alone; nothing is
  swapped, and Put back has no saves to move. **No**: the slot's saves are swapped with the title's while the game runs, as in
  earlier versions. The saves are the same files either way (one folder per user in the slot), so the option can be changed at
  any time. Only the account's saves are served this way; a game's device, cache or downloaded-data saves are still the
  title's. Not used for a 32-bit game, with Service stand-ins set to No, or with a kaiHEN before 20261201: the log says when.
- **In place of itself** (its own installed copy): the settings say so, and recommend the console's saves, which it uses by
  default; a save slot of the card can be chosen instead (the console's are then copied aside and put back after).
- **A game whose dump doesn't say how large a save it needs** (some NUP dumps have no control data, and it isn't installed): its
  size is taken from its saves on the card, if any; with none, the settings say it isn't known before it starts, and **Y** offers
  to enlarge the title's save to a size most games fit in (32 MB, journal 16 MB), after a red question. `make <name> --save
  <size> <journal>` (as `16M 8M`) gives it by hand.

| A game's settings, before it starts | Choosing the title it runs in place of |
|---|---|
| <img src="docs/settings.png" alt="A game's settings: the title it runs in place of, the save slot, and Start" width="420"> | <img src="docs/options.png" alt="The titles of the right kind, with what can and can't start now" width="420"> |
| **When the title's game card isn't in** | **Put back and restore saves** |
| <img src="docs/card.png" alt="The steps, in order: close this title, insert the card, start that title" width="420"> | <img src="docs/restore.png" alt="Putting everything back, with progress" width="420"> |

## What is experimental about it

- The game runs with the installed title's description (its `main.npdm`, which the console checks and can't be replaced): its
  permissions, its memory, its main thread. A game that asks for something that title doesn't have may not start.
- **The memory the console keeps for the game's process** (its system resource size): with Whole RomFS and kaiHEN 20261201 or
  the fork, the game gets its own: the launcher puts the title's own `main.npdm` in the game's code with the game's size and main
  thread stack where they are larger, which kaiHEN 20261201 serves since its signed part and permissions are the title's
  (Put back removes it). With
  Whole RomFS set to No, a title that keeps less than the game asks for isn't chosen, since a game that asks for more closes as it
  starts: with stock kaiHEN, set it to No for such a game.
- **Services**: the game is refused the services the title doesn't allow it (each `main.npdm` lists them), and a refusal
  usually closes it. With **Service stand-ins** **Yes** (the first row of Donor options and of the screen before a start: Yes by default for Switch games, **No by default for Switch 2 games and Switch 2 Editions** since 0.3.1, as the module kept those from starting) and kaiHEN 20261201 or later,
  a module put in the game's code (the kaiHEN fork's `standin`, `/switch/nx2-layered/standin.nso`) answers such a service with
  nothing instead: what the game does with it (the network, say) doesn't work, and the game goes on. Graphics, input, files and
  sound are never stood in for. With it off, the settings say before a start when the title doesn't allow services the game
  uses, and **+** starts it all the same.
- **The name filter**: a game that checks a name as it is entered (the console's profanity filter) closes there in place of a
  title that doesn't allow that filter. `make` gives such a game a copy of its own `sdk` whose filter needs no service and lets
  every name through, and the game runs with it when Donor options' **Name filter stand-in** (advanced) is **Yes**, the default.
  Put back gives the game's own `sdk` back. The services warning then leaves the filter out.
- **The title's save is the size that title's own data asks for**, and the game can't make it larger. When it is smaller than the
  game's, the settings say so (saving may fail, or the game may close when it saves), and the automatic choices prefer a title
  with a save large enough.
- Run in place of its **own** installed copy, the game gets that copy's installed update, add-on content and saves, which may not
  match the version on the card. Allowed by default; Donor options can turn it off.
- **Add-on content (DLC)** isn't given to a game run this way, unless the title it runs in place of has it installed.
- That the console starts the chosen title by itself hasn't been tried on every setup: if it doesn't, open that title from HOME.
- **kaiHEN 20261130.1 and later** (as civ-autoloader 1.4 installs) opens the homebrew menu over a Switch game through that
  game's own LayeredFS folder, and holds that folder while it runs. A game in place of that same title then can't be moved out:
  opened again, the same game starts as it is; another game, title or save slot asks for the homebrew menu over another title
  first. Put back checks that the game really left the title's place, and keeps the state and the saves as they are when it
  didn't. Native Switch 2 titles aren't affected.

## If something goes wrong

| File | What it says |
|---|---|
| `/nx2/<name>/layered-log.txt` | What the program did the last time it was opened, step by step: what it put back, the titles it found, the one it chose and why, the saves it copied, what it moved, and what it asked the console to start |
| `/nx2/<name>/card-check.txt` | Written when the program asks for a game card: what the console said of that title. If the title is a digital game and it still asked for its card (a false positive), close the title, open that game from HOME (it starts yours), and send this file |
| `/nx2/restore-log.txt` | What Put back and restore saves did |
| `/kaihen/layeredfs/status.txt` | Written by kaiHEN when a game starts: the folder the last game's code and files were read from |
| `/nx2/.npdm/<title>.npdm` | A copy of each title's description, as it was read (its kind, memory and services come from it) |
| `/nx2/<name>/mods-in.txt` | While the game is in a title's place: each of its mods' files that was moved in, and from where |

Send them with a report. A game's files kept by nx2-relink (`/nx2-relink/<name>/`) are offered to be moved to `/nx2/` the first
time its program (or Donor options) is opened.

## License

MIT (LICENSE). kaiHEN, devkitPro and ounce-devkit are their authors'. `layered/standin.nso` (the service stand-in) is built from the kaiHEN fork's `standin/` and is GPL-2.0-only as kaiHEN is; its source is in [Olmectron/kaihen](https://github.com/Olmectron/kaihen/tree/nx2-20261201/standin).
