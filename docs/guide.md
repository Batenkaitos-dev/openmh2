# OpenMH2: a guide for players

OpenMH2 lets you play **Monster Hunter 2 (Dos)** on a PC, from your own copy of the game. This guide takes you from
nothing to playing: what you need, the first start, the launcher, the controls, your saves, the settings and extras,
and what to do when something goes wrong. The README has the short version. If you want to change the code, see
`CONTRIBUTING.md`.

## 1. What it is, and what you need

OpenMH2 is not an emulator. It runs the game's own code directly on your PC, with new parts, written from scratch, in
place of what the PlayStation 2 did for the game: its system software, graphics, sound and memory cards. None of Sony's
or CRI's code is in it.

With the extras below turned off, the game plays as it did on the PS2, frame by frame. That includes its math. A PC
does some sums slightly differently from the PS2 (for positions, physics, the camera and damage), so OpenMH2 always
does them the PS2's way. Before, this fix had to be applied externally; in OpenMH2 it is built in.

**It contains no part of the game's data.** The game's files come from your copy of the disc. Everything made from
them (the game archive, `mh2-core`, your textures and save states) stays on your PC. Please don't share those.

You need:

- **A copy of the game:** Monster Hunter 2 (Dos), PS2, NTSC-J, version 1.04 (boot file `SLPM_662.80`), as a disc
  image (`.iso`) or as a folder with the disc's files (the one with `SYSTEM.CNF` in it). Other versions and regions
  don't work. If yours doesn't match, OpenMH2 tells you which file is different.
- **A PC:** Windows 11 (64-bit), or Linux (64-bit; Ubuntu 24.04 is the tested system); a graphics card and driver
  with Vulkan 1.2; 8 GB of memory; and about 5 GB of free disk space (about 10 GB to build from source). The game
  archive alone is 2.7 GB.
- **Git**, only if you build from source. The setup script installs Python and the other tools for you.

## 2. Installing

### From a release (most players)

1. Download the release for your system, Windows or Linux, and unpack it anywhere you like.
2. Run `mh2` (`mh2.exe` on Windows). The launcher opens and walks you through the first start (section 3).

You don't need to install anything else. To move OpenMH2 somewhere else, move the whole folder. Keep the `kit` folder
in it: it holds the tools that build the game on your PC, and the launcher needs them again after an update.

### Building from source

Building from source is for modders and for anyone who wants to check the code. You build OpenMH2 once. Plan for
about 15 minutes after the downloads (the setup downloads about 2 GB of tools, mostly the compiler).

On Linux:

```sh
tools/setup.sh                    # apt packages (asks for sudo; --no-apt skips them), then the pinned tools into tools/deps
source tools/env.sh               # in every new shell
export MH2_ORIG_DIR=/path/to/your/game/files     # the folder with the .iso, or the one with SYSTEM.CNF

python tools/configure.py --split-only
python tools/content_gen.py --jobs 8
python tools/asset_c.py config/assets/lbguild/lbguild.txt build/assets/lbguild/lbguild.c
python tools/pc/build.py --target core      # mh2-core, 32-bit
python tools/pc/build.py --target host      # mh2, mh2gs and mh2movie in build/pc/linux-x86_64
```

`tools/setup.sh` installs its packages with `apt`. On another Linux distribution it prints the list of packages it
needs (it also does with `--no-apt`). Install their equivalents yourself, then run `tools/setup.sh --no-apt`.
FFmpeg's libraries (for the movies) are installed prebuilt and checked against their SHA-256, like every download.
`tools/setup.sh --build-ffmpeg` builds them from FFmpeg's source instead (it needs `make`), and so does the setup
automatically if the download fails.

On Windows (PowerShell, no WSL needed):

```powershell
powershell -ExecutionPolicy Bypass -File tools\setup.ps1
. .\tools\env.ps1                                              # in every new shell
$env:MH2_ORIG_DIR = 'C:\path\to\your\game\files'

python tools\configure.py --split-only
python tools\content_gen.py --jobs 8
python tools\asset_c.py config\assets\lbguild\lbguild.txt build\assets\lbguild\lbguild.c
python tools\pc\build.py --target core
python tools\pc\build.py --target host
```

`setup.ps1` installs FFmpeg's libraries prebuilt and checks them against their SHA-256. `setup.ps1 -BuildFFmpeg`
builds them from FFmpeg's source instead. That is the one step that needs WSL (with make, curl and xz-utils), and
the setup does it automatically if the download fails.

`MH2_ORIG_DIR` is only read from, never written to. The first three commands read your copy and write `build/`. They
take a few minutes. The result is in `build/pc/<system>-x86_64/` (the program `mh2`, the graphics library `mh2gs`,
the movie library `mh2movie` and the libraries they need: SDL3 and FFmpeg's) and in
`build/pc/<system>-i686/core/` (the game, `mh2-core`). `mh2` finds the game next to itself or in that tree. It looks
for the game archive (below) in this order: the `archive` setting, `mh2-disc.arc` next to `mh2`, the user data folder
(section 7), and `build/port` of the tree.

If you move the program, move these together: `mh2`, `mh2-core`, `mh2gs`, `mh2movie`, SDL3's library and FFmpeg's
five libraries (on Windows their `.dll` files; on Linux `mh2` finds the libraries next to itself). `mh2-core` is made
from your copy and holds the game's code and data: **never give it to anyone.**

**The game archive.** The game reads its disc from one file, `mh2-disc.arc` (2.7 GB). A small file next to it,
`mh2-movies.txt`, holds the timing of the movies. The launcher makes both (section 3). If you prefer a command:

```sh
python tools/port/make_archive.py                       # build/port/mh2-disc.arc
python tools/pc/movie_table.py --lib build/pc/linux-x86_64
```

(On Windows: `build\pc\windows-x86_64`.) Either way you get the same two files, byte for byte.

## 3. The first start

Run `mh2` (`mh2.exe` on Windows; from a source build, `build/pc/linux-x86_64/mh2` or `mh2.exe` in
`build\pc\windows-x86_64`). A window opens: the **launcher**. The first time, it takes you through a short setup. You
can leave any step (**Set up later**) and come back to it the next time you start.

1. **Your game files.** The launcher looks for your copy of the game next to `mh2`, in the folder above it and in the
   folder `MH2_ORIG_DIR` names, and offers what it finds. You can also choose a disc image or a folder yourself.
2. **Creating the game archive.** This is a copy of your disc in one file. It needs 2.7 GB of free space, and the launcher
   shows how much you have. It checks each file against the NTSC-J disc first, and names any file that doesn't match.
   **Cancel** stops the work and removes the half-written file. At the end it times the game's movies, once. From now on
   the game runs from the archive, and you can put your disc away.
3. **Building the game** (releases only). The launcher builds the game on your PC from the archive. This takes 5 to 15
   minutes and about 2.5 GB of free disk space while it runs. You can do other things on your PC in the meantime, but
   leave the window open. **Cancel** stops it and cleans up. After an update of OpenMH2, choose **Build the game** on the
   Home page to build it again. It doesn't ask for your disc.
4. **Your save.** Start a new memory card, or bring your cards from an earlier version (section 5). You only see this
   step when there is no card yet.

If you move or delete the game archive later, the launcher opens on Home and says so, and the Game archive page makes it
again. The archive is kept in the user data folder (section 7), or wherever you set `archive = FILE`.

## 4. The launcher

When you start `mh2`, the launcher opens before the game. You can move through all of it with a gamepad, the keyboard or
the mouse:

| To | Gamepad | Keyboard | Mouse |
|---|---|---|---|
| choose a row | D-pad or left stick, up and down | up and down arrows | point at it |
| change a value | D-pad or left stick, left and right | left and right arrows | click its arrows, or use the wheel |
| open or confirm | Circle (the right button) | Enter or `L` | click |
| go back | Cross (the bottom button) | Esc or `K` | right click |
| move through a long page | L1 and R1 | Page Up and Page Down | the wheel |

Hold a direction and it repeats. Going back takes two presses: the first moves to the last row (Back, or Quit on Home),
and the second takes it. **F11** or **Alt+Enter** switches between a window and fullscreen. The line at the bottom
explains the row you are on. There is one thing a gamepad can't do: the windows that ask for your disc image or folder
belong to your system, so you need the mouse or the keyboard there, once, when you make the archive.

| Page | What it has |
|---|---|
| **Home** | **Play**, the pages below, **Skip launcher** (turn it on to go straight into the game) and **Quit**. In a release it also has **Build the game**, which shows whether the game is built. If something is wrong with the game archive, a line at the top says so |
| **Game archive** | where your archive is, its size and your free space; **Create from disc image...** or **Create from folder...**; choose another archive; **Create movie table** (shown only when the table is missing) |
| **Memory cards** | the card in each slot, the cards in the folder, **New card...**, **Import cards from an earlier version...**, open the memory cards folder |
| **Graphics** | anti-aliasing, high resolution, frames per second, image scaling and its sharpness, fullscreen, V-Sync, mute, saving and using textures, the renderer (Windows), the graphics card |
| **Game** | widescreen, **Widescreen HUD** (grey while widescreen is off), Offline Dundorma, **Frontier controls**, fast loading, keyboard text input, the save states folder, and four pages: the Japanese keyboard's keys, **Cameras** (the free camera, and **Camera settings** for the camera on the right stick), the save state, pause and speed keys, and **Controller** (the gamepad you play with, **Left stick in menus**, and what the buttons do) |
| **Content** | your texture packs: which ones are on and in what order, and how much memory they may use. Below the list, **Translation pack** chooses a translation (**Off**, or a folder of `text_packs`; Left and Right), **Pack check** says whether the game accepts it, and **Open translation packs folder** opens where they go. [Translation packs](#translation-packs), below, has the rest |
| **Folders and logs** | open the user data folder and the logs folder, show the last log, and see where your photos and settings are saved |

When you have changed something on the Graphics, Game, Camera settings or Controller page, **Defaults** appears at the
end of it and puts the page back to normal.

Your changes are saved in `mh2.ini` when you press **Play**, or when you answer **Yes** to "Save changes?" as you
quit. Only the lines you changed are touched, so your own comments and lines stay. A setting you gave on the command line
(`--ssaa 8`) is shown with "(command line)". It counts for this start only, and the file keeps what it had.

If you turned on **Skip launcher** and want the launcher back, start `mh2` with `--launcher`, or hold
**Shift** while it starts (Windows). It also opens by itself when the game can't start without it, because the game
archive or its movie table is missing or doesn't suit this version.

## 5. Playing

**The window.** The picture keeps the PS2's shape (4:3) unless you turn widescreen on. **F11** or **Alt+Enter**
switches to fullscreen and back. Closing the window ends the game, so save first, as on the PS2.

**The controls.** Plug in a gamepad and play. The buttons go by their place: the bottom button is Cross, right is Circle,
left is Square, top is Triangle, and the triggers are L2 and R2. On the keyboard:

| Controller | Keyboard |
|---|---|
| D-pad | arrow keys |
| Cross, Circle, Square, Triangle | `K`, `L`, `J`, `I` |
| L1, R1 | `Q`, `E` |
| L2, R2 | `1`, `3` |
| L3, R3 | `2`, `4` |
| Start, Select | `Enter`, `Backspace` |
| left stick | `W A S D` |
| right stick | `T F G H` |

To change a button, add a line to `mh2.ini`: `key.cross = Space` puts Cross on the Space bar, and `pad.l2 = lefttrigger`
puts L2 on a gamepad's left trigger (`none` leaves the button empty). Your changes to Circle and Cross count in the
launcher too.

**Your gamepad and the menus.** The launcher's **Controller** page is on the Game page.

- On the PS2, the game's menus only listen to the D-pad, and the left stick moves your hunter. Turn on **Left stick in
  menus** (`menu_stick = on`) and the stick moves through the menus too. It is off by default, and while you hunt
  nothing changes.
- If you have more than one gamepad, the **Gamepad** row chooses which one plays (`gamepad = NAME`). Normally it is the
  first one your PC finds.
- The rest of the page shows what the buttons do.
- If OpenMH2 doesn't recognise your gamepad, put a file named `gamecontrollerdb.txt` in the user data folder (section
  7), with your gamepad's line in it. The community list of that name, SDL_GameControllerDB, has lines for hundreds of
  gamepads. OpenMH2 reads the file each time it starts.

**Your saves: memory cards.** The game saves to memory cards, as on the PS2. They are files in the `cards` folder of the
user data folder, in the same format PCSX2 uses (8 MB, `Mcd001.ps2`). If something stops in the middle of a save, the
card is not damaged.

- The first card is made for you at the first start. For another one, use **New card...** on the Memory cards page.
- To bring in a card from PCSX2 or another emulator, run `mh2 --import-card FILE`. It copies the card into the cards
  folder and quits. Your original is never changed, and a card of the same name is never overwritten. Then choose the
  card on the Memory cards page (or set `card1 = NAME`) and start the game. For the cards of an earlier version of
  OpenMH2, the page has **Import cards from an earlier version...**.
- `card1` and `card2` in `mh2.ini` (or the same rows on the page) say which card is in each slot. `cards = FOLDER`
  names another folder.
- Two copies of OpenMH2 can't use the same card at the same time. The second one says so and stops.

**Save states.** A save state is a snapshot of the whole game that you can come back to, even from the middle of a fight.
It is separate from the game's own save. `Home` saves to the chosen slot, `End` loads it, and `Page Down` and `Page Up`
choose one of the ten slots. A line on the screen says what happened.

- Loading a save state doesn't change your memory cards.
- You can't save one while a movie plays or while you are typing.
- A save state only loads in the version that made it, with the same settings: widescreen, Offline Dundorma and keyboard
  typing. The renderer, anti-aliasing, high resolution and texture packs can change. If one won't load, the line on the
  screen says why.
- They are kept in the `states` folder of the user data folder (`states = FOLDER` changes it).

**A save state holds data from your disc, so please don't share it.**

## 6. Settings and extras

### mh2.ini

The launcher saves your settings in `mh2.ini`, and you can edit the file yourself too. Each line is `key = value`, and
anything after a `;` or `#` is a comment. For a key on your keyboard, `none` means no key. If there is an `mh2.ini` next
to the program, OpenMH2 uses that one, and otherwise the one in the user data folder. `--config FILE` uses another file,
`--set KEY=VALUE` changes one setting for a single start, and `mh2 --help` lists every option and every key (except
`pack.NAME`).

| Key | What |
|---|---|
| `archive = FILE` | the game archive (keep `mh2-movies.txt` next to it) |
| `cards`, `card1`, `card2` | the memory cards (section 5) |
| `launcher = off` | start the game without the launcher |
| `fullscreen`, `vsync = auto/on/off`, `mute` | the window and the sound (vsync auto: on in fullscreen only) |
| `ssaa`, `hires`, `fps`, `scaling`, `sharpness`, `widescreen`, `widescreen_hud`, `offline_hub` | graphics and game options (below) |
| `renderer`, `graphics_card` | what draws the game (below) |
| `texture_dump`, `texture_packs`, `textures`, `texture_cache_mb`, `texture_preload`, `pack.NAME` | textures (below) |
| `text_pack = off` | a translation: the name of a folder in `text_packs` in the user data folder, with the translation's files and text (a save state made with a pack loads only with that pack). [The translation pack guide](translation-packs.md) is for making one: the tools' commands, the pack's files, every message the checker prints, and the limits |
| `usb_keyboard`, `usb_keyboard_toggle`, `usb_key_*` | keyboard text input (below) |
| `states`, `state_key_*` | save states |
| `fast_loading`, `fast_forward_cap`, `pace_key_*` | speed and pause (below) |
| `freecam_*`, `pictures` | the free camera and photo mode (below) |
| `frontier_controls = on/off` | the attacks on the face buttons and the camera on the right stick (below) |
| `menu_stick = on/off` | the left stick moves through the game's menus too (section 5) |
| `gamepad = first` | the gamepad you play with: `first` for the first one found, or a gamepad's name |
| `key.NAME`, `pad.NAME` | your own keys and buttons (section 5) |

### The extras

**Every extra but the frame rate is off by default.** The frame rate starts at 60, which changes only the picture. Set it
to 30, with no other extra on, and you see and play the game exactly as on the PS2. The free camera is on a key (`F9`)
and does nothing until you press it.

**Anti-aliasing and high resolution.** These make the picture nicer and never change how the game plays. Anti-aliasing
(`ssaa = 2`, `4`, `8` or `16`; 1 is off) smooths out jagged edges. High resolution draws the game in more detail, which
looks sharper in a large window:

- 2x (`hires = on`) is twice the original width and height (1280x896), and turns anti-aliasing up to at least 4x.
- 4x (`hires = 4`) is four times the original width and height (2560x1792), with 16x anti-aliasing. With the standard
  renderer it needs a strong GPU and a few hundred MB more memory. On integrated graphics, use 2x or the new renderer.

Both settings ask more of your graphics card: 4x anti-aliasing suits most cards, while 16x and high resolution want a recent
one. At 120 and 144 frames per second, a high setting can bring the frame rate down. If your card can't make the 4x picture,
OpenMH2 tries 2x, and if it can't manage that either, it goes on without both and says so in the log. When you turn high
resolution off again, anti-aliasing stays where it was turned up to, so check that row too. Movies stay as they are.

**Frames per second** (`fps = 30`, `60`, `120` or `144`; the Graphics page). The game itself always takes 30 steps a
second, as on the PS2. At 60, 120 or 144, OpenMH2 draws extra frames between those steps, so movement looks smoother
and the game plays just the same. 60 is the default, and 30 is the game's own picture. On a PC with fewer than 8
processor threads, 120 and 144 run at 60. If your PC falls behind, OpenMH2 goes down to a lower rate by itself.

**The renderer** (`renderer = standard` or `new`; the Graphics page, on Windows). The renderer is the part of OpenMH2 that
draws the game. `standard` is the one you know. `new` is much lighter on your graphics card and is still in testing, so
something may look wrong: please tell us if it does. It needs Vulkan 1.3. If it can't start, the game starts with
`standard` and says so.

**Graphics card** (`graphics_card = auto`, or a card's name; the Graphics page). On a PC with two graphics cards, this
picks the one that draws the game. `auto` takes the dedicated card if there is one. The page lists your cards by name.
If the card you picked is gone, OpenMH2 goes back to `auto` and says so. The first start on another card takes a little
longer.

**Image scaling** (`scaling = smooth`, `sharp` or `whole`, and `sharpness = low`, `medium` or `high`; the Graphics page).
The game's picture is small by today's standards, so it is stretched to fit your screen. This setting is about how.

- `smooth`, the default, is soft and fills the window.
- `sharp` keeps edges and small details crisper. `sharpness` sets how much; `high` is the crispest, and may show a thin
  halo along hard edges. It uses a little processor time, and a lot of it with high resolution at 4x.
- `whole` makes each of the game's pixels a crisp square, with nothing blurred. The picture can then only grow in whole
  steps, so it has black borders (at 4:3, it is three times the original on a 1440p screen and four times on a 4K one).
  With high resolution on, the steps are two or four times as large, so the picture can be smaller than with `smooth`. If
  not even one step fits your screen, you get the `smooth` picture.

**Widescreen** (`widescreen = on`, the Game page). The game fills a 16:9 screen, and you see a third more of the world to
the sides. The HUD, menus and text keep their shape, and movies stay 4:3 with black bars. Widescreen changes what the
game's camera sees, so a save state made with it only loads with it.

**Widescreen HUD** (`widescreen_hud = centered` or `corners`, or `--widescreen-hud corners`; the Game page). With widescreen on,
`corners` moves the clock, the gauges, the map and the item box out to the corners of the screen. `centered`, the default,
keeps them closer to the middle, where a 4:3 screen has them. Menus and messages stay in the middle either way. It only
changes the picture, never how the game plays.

**Offline Dundorma** (`offline_hub = on`, or `--offline-hub`; the Game page). Visit Dundorma, the online town, without an
internet connection. You can take its online quests and earn Hunter Rank, awards and rewards, saved to your memory card
as usual. There is no online play, and nothing is sent anywhere.

- **Getting there.** Walk out of the gate at the end of the village. Your hunter must have been saved in the village: if
  you saved somewhere else, the gate stays shut, so go back to the village and save there first. The town's exit
  leads back to the village.
- **In the town.** You will find the tavern, the workshop, the arena, the elders' hall and your own house. The elders'
  hall opens from Hunter Rank 31, once you have cleared the second gate quest.
- **Quests.** The tavern's quest counter lists the online quests for your Hunter Rank. More maps open as you go up: the
  snowy mountains at rank 5, the volcano at 11 and the towers at 22. Choose a quest, pay the fee, and get the stamp. The
  official desks give the events and the gate quests (the hunting trials at Hunter Rank 11, 17, 31, 41 and 51).
- **Setting out.** With a quest taken, go through the gate at the tavern's stair. If the season or the time of day has
  changed since you took the quest, the game won't let you leave: cancel the quest at the counter and take a new one.
- **The quest.** You hunt alone, with the offline rules. Afterwards you get your Hunter Rank points (each faint costs 20),
  awards and rewards as in the online game, and you come back to the counter you started from.
- **Saving.** When you return, the game asks whether to save. Your card keeps your Hunter Rank and points, cleared
  quests, awards, money and items. If you quit in the town, you start in the village the next time, at your last save.
- **Good to know.** A save state made with Offline Dundorma on only loads with it on. The elders' forecast is rolled on
  your PC instead of by a server, so it can list different quests than the online game would have.

**Textures.** Turn on **Dump textures** (`texture_dump = on`) and OpenMH2 saves the textures the game draws as PNG files,
in the `dump` folder of the textures folder (`textures` in the user data folder, or `textures = FOLDER`). Turn on
**Use texture packs** (`texture_packs = on`) and it shows yours in place of the game's. A pack is a folder in the `packs`
folder, which the Content page opens for you.

To use packs:

- The Content page lists them. Left and Right turn a pack on or off, and **Enter** opens a small menu to move it up or
  down. When two packs change the same texture, the one higher up wins. In `mh2.ini` these are the `pack.NAME` lines
  (`on` or `off`), in the same order. A new pack starts out on, below the others.
- **Preload texture packs** (`texture_preload`, on by default) loads them before the game starts. What doesn't fit in
  memory loads the first time you see it, and the original shows until then. **Texture cache (MB)** (`texture_cache_mb`,
  16 to 16384; normally 1024) says how much memory they may use on your PC, never more than half of what is free, and
  again on your graphics card.

To make a pack:

- Keep the names of the saved files. A name says what the texture is, not where it was used. For example,
  `T8_256x256_5f3a9c1d2b7e4a60_91c2d3e4f5a6b7c8.png` is a 256x256 texture with 8-bit colour indices, then a code for
  its picture and a code for the palette it was drawn with. Leave the palette's code out, and your file covers every
  palette of that texture; a file with the full name wins over it.
- Your picture can be the original size or 2, 3, 4 or more times as large, in the same shape: 512x512, 768x768 or
  1024x1024 for a 256x256 texture. Alpha 255 is fully solid.
- A `.dds` file (BC7, 2D, sizes a multiple of 4) loads faster than a PNG. Its alpha works the same way.
- Folders inside a pack can be as deep as you like. A file that can't be used is named once in the log, and the game's
  own texture is drawn.
- A `pack.txt` in the pack with a line `author = NAME` shows your name in the list.
- A few textures can't be saved or replaced: the ones the graphics card draws itself, and those with several detail
  levels. The log says how many.
- Please don't share what you saved from the game: it is the game's own art. A pack you made yourself is your own work.

**Translation packs** (`text_pack = off`, the Content page). A translation pack is a folder that replaces the game's text
(the dialogue, the quests, the menus). OpenMH2 comes with none: it gives you the tools to make one, and
[the translation pack guide](translation-packs.md) says how. To use a pack, put its folder in the `text_packs` folder of the
user data folder (the Content page's **Open translation packs folder** opens it, and makes it when it is not there).
On the Content page, below the texture packs, **Translation pack** then lists **Off** and each folder of `text_packs`,
by the name in the folder's `pack.ini` (the folder's own name when it has none). Left and Right choose, and **Enter**
goes on to the next choice and round to **Off**. The choice is written to `mh2.ini` as `text_pack = NAME` when you press
**Play**, or answer **Yes** to "Save changes?".

- **Pack check** shows under the choice and says whether the game accepts the pack. It is the check the game makes when it
  starts, made without starting it: the pack's `pack.ini`, its character map, its text table (`text.tsv`) and its
  files. When the game refuses the pack, the line at the bottom says why, Home's Content row says "translation
  refused", and **Play** stops with the same words until you choose another pack, or **Off**.
- With no folder in `text_packs`, the row says "none installed".
- A folder whose name `mh2.ini` cannot hold (a `#` or `;` in it, or spaces at either end) is not listed: **Packs not
  listed** counts them. Rename the folder to choose it.
- A pack given on the command line (`--text-pack NAME`) shows "(command line)" and is not changed here. `text_pack` can
  also be a path to a pack's folder; the row then shows the path.
- A save state made with a pack loads only with the same pack (section 5, "Save states").

**Keyboard text input** (`usb_keyboard = on`, the Game page). On the PS2, you could plug in a USB keyboard for names and chat,
and this option lets your own keyboard play that part. As you type, romaji becomes kana, Space and the arrow keys convert,
and Return accepts.

Your keyboard is also the game controller, so it switches between the two. It starts out as the controller. The
**typing key** (`usb_keyboard_toggle`; `ScrollLock`, or choose another such as `F10` on a laptop without it) switches to
typing and back. While you type, no key presses a controller button, and the window's title and a line at the top right
say "USB keyboard: typing".

The game was made for a Japanese keyboard, and six of its keys don't exist on others. These keys stand in for them:
`usb_key_yen` is `Backslash`, `usb_key_henkan` is `Pause`, `usb_key_muhenkan` is the menu key, `usb_key_kana` is
`Right Alt`, `usb_key_zenkaku` is the grave accent, and `usb_key_ro` has none. The Game page's Japanese keyboard keys
page shows all six.

**Fast loading, fast-forward and pause.** These change how long you wait, never what the game does. The keys are on the
Game page's Save state, pause and speed keys page.

- **Fast loading** (`fast_loading = on`, the Game page) cuts the wait on loading screens: going from the village to a hunt
  takes under 2 seconds instead of about 6. Movies, music, voices and fades keep their normal speed.
- Hold the **fast-forward key** (`pace_key_fast`, the grave accent `` ` ``) to speed the game up, to 4 times its normal
  speed unless you choose another limit (`fast_forward_cap`: 2, 3, 4, 6, 8 or `none`). The sound is off while you hold it.
  It does nothing in a pause, in a movie or while you type.
- **`Pause`** (the Pause/Break key, `pace_key_pause`) pauses the game and keeps the picture on the screen, with the word
  PAUSED. Press it again to go on. While the game is paused, `Period` (`pace_key_step`) moves it forward one frame, and
  keeps going while you hold it. On a laptop with no Pause key, set another one with `pace_key_pause` in `mh2.ini`.

**The camera on the right stick.** In the original, the D-pad turns the camera: left and right turn it, up and down move
it between four heights, and L1 swings it behind your hunter. **Right stick camera** (`camera_stick`) lets a
gamepad's stick do the same. It is on the Camera settings page: Game, then Cameras, then Camera settings.

The game already attacks with the right stick, so you choose when the stick is the camera:

- `hold` is for hunting. Hold L3 (the left stick's click) and push the right stick to turn the camera. Let go, and a flick
  of the stick is an attack again. If you let go of L3 with the stick still pushed, the game waits until the stick is back
  in the middle, so you don't attack by accident.
- `on` makes the stick the camera all the time, for when you aren't fighting.

**Modern camera** (`camera_modern = on`) lets the stick turn the camera freely in any direction, not in the D-pad's
steps. It works with `hold` or `on`, and a save state made with it needs it on. You can also flip the camera's direction
(`camera_stick_invert`: `x`, `y`, `xy` or `none`) and set how fast it turns (`camera_stick_speed`: 25, 50, 75 or 100, where
100 is as fast as the D-pad). Two more settings are in `mh2.ini` only: `camera_stick_button` is the button to hold instead of
L3, and `camera_stick_which` is the stick, `right` or `left`. The camera moves in hunts and in the dojo. In the village it
stays as it is, because the D-pad doesn't turn it there either.

**Frontier controls.** Attacks are on the face buttons and the camera is on the right stick, as in Monster Hunter Frontier.
Turn it on with **Frontier controls** on the Game page. It's off by default. It also turns on the Modern camera; its speed and
direction are on the Camera settings page.

| Button | In the field |
|---|---|
| Triangle, Circle | attacks. With the weapon away, Triangle draws it, and Circle gathers, carves and talks |
| Triangle + Circle | a third attack |
| R1 | with the weapon drawn: guard, aim or the weapon's own R1 move. With it away: run |
| R1 + Triangle + Circle | with the weapon away: draws it straight into its R1 move. The bowguns draw and reload, the bow draws with a stab |
| Square | sheathes the weapon. With it away: uses the selected item |
| R1 + Square | sword and shield: uses the selected item while guarding |
| Select | kick. Great sword drawn: the strike |
| L1 | tap: turns the camera behind your hunter. Hold: the item bar |
| L2 + R2 | chat |
| L2 + D-pad up | zooms the map |
| Right stick | camera |
| Cross, Start, the D-pad, the left stick | as in the original |

| Weapon | Triangle | Circle | Triangle + Circle | R1 |
|---|---|---|---|---|
| Great sword | charge. Tap: uncharged slash | left sweep | right sweep | guard |
| Long sword | slash | thrust | fade slash | spirit slash, when you let go or after a short hold |
| Sword and shield | combo | side slash. Guarding: guard slash | jump slash | guard |
| Dual swords | combo | right slash. Left stick to the left: left slash | jump slash. In demon mode: demon dance | demon mode |
| Hammer | combo | down attack | same as Triangle | charge |
| Hunting horn | left swing, then right swing | down swing | slam | play |
| Lance | thrust | upper thrust | charge | guard |
| Gunlance | thrust | shell. Guarding: reload | upper thrust. Guarding: wyvern's fire | guard |
| Bowguns | reload | fire | melee | tap: scope. Hold: aim |
| Bow | charge while held | stab | coating | aim |

The notes of the hunting horn are Triangle, Circle, both together and Square. The sword and shield's shield bash has no button
with these controls.

In the village and in menus, the buttons are the original's, and R1 also runs in the village.

**The free camera and photo mode.** Press `F9` in the village or in a hunt, and the camera is yours. It starts where the
game's camera is, and the game goes on around it.

- `W A S D` fly, and `Q E` go down and up.
- The mouse looks around, and its wheel changes the speed. `Shift` is faster and `Ctrl` is slower.
- `Z X` zoom, and `R` goes back to the game's view.
- `Tab` gives the controller back to the game (and takes it again).
- `Space` freezes the game while the camera still flies, and `.` moves it forward one frame.
- `H` hides the HUD, and shows it again.
- `P` takes a photo, and `Escape` or `F9` leaves.

With a gamepad, the left stick flies, the right stick looks around, L2 and R2 go down and up, and L1 and R1 change the
speed. If you want to turn the free camera on from the gamepad too, set `freecam_pad_toggle = on` and press both sticks in
together (L3 and R3). The game then feels a press of just one stick a tiny moment late (60 ms).

While you fly, the game gets no button presses. Set `freecam_game_input = pad` to keep playing with your gamepad while the
keyboard and mouse fly the camera. `freecam_speed` is how fast it flies (normally 400). Most of the keys can be changed in
`mh2.ini` (`freecam_key_...`; `mh2 --help` lists them). Your photos are PNG files in the `pictures` folder, at the size
you play at, named by date and time (`MH2-YYYYMMDD-HHMMSS.png`).

It works in the village and in hunts; in menus the game gets its controller back by itself. Flying around doesn't change
your game, though a pause during a loading screen can shift the quest clock by a fraction of a second. Some things are only
there for the game's own camera, such as an area's haze and dust, so you may see them end if you fly far away.

## 7. Where things are

**The user data folder** is `%APPDATA%\mh2-decomp\mh2` on Windows (paste it into Explorer's address bar) and
`~/.local/share/mh2-decomp/mh2` on Linux. The launcher's **Folders and logs** page opens it. It holds:

- your memory cards (`cards`), save states, textures and photos (`pictures`);
- your settings (`mh2.ini`);
- the log of the session (`mh2.log`), and the five before it (`mh2.1.log` and so on);
- the game archive (`mh2-disc.arc`, 2.7 GB) and the movie table (`mh2-movies.txt`), unless you set `archive = FILE`;
- in a release, the built game (`core`);
- on Windows, a crash dump if the program crashes.

It all stays on your PC: nothing is sent anywhere. (The folder keeps the project's first name, so that cards from earlier
versions are found.)

A save state takes 6 to 16 MB a slot, a memory card 8 MB, and a saved texture about 100 KB (at most 20,000 of them in a
session).

## 8. When something goes wrong

1. **Read the log.** The launcher's Folders and logs page shows the last one, and `mh2.log` is in the user data folder.
   It says what OpenMH2 started with (the settings, the graphics card, the game archive) and why it stopped.
2. **The launcher says the game archive is missing, or doesn't work with this version.** Open the Game archive page and use
   **Create from disc image** or **Create from folder**. If it names a file that doesn't match, your copy is
   another version or is damaged: only the NTSC-J v1.04 disc works. If it says the movie table is missing, see item 5.
3. **"The game isn't built yet", or the build fails** (releases). Choose **Build the game** on the Home page. If it
   fails, use **Try again** or **Open logs folder**. The usual reasons are a full disk (it needs about 2.5 GB while it
   runs) and a virus scanner that blocks the programs in the `kit` folder. Allow the folder and try again.
4. **"mh2-core could not be started".** The game itself, `mh2-core`, isn't where `mh2` looks for it. In a release, build
   the game from the launcher. From a source build, build the core (section 2) and put `mh2-core` next to `mh2`.
   (`--core PATH` names it elsewhere, but it makes the run an automated one: no launcher, and it stops unless you
   also name a cards folder, as in `--core PATH --set cards=FOLDER`.)
5. **The movies don't play, or the movie table is missing.** `mh2movie` and FFmpeg's libraries must be next to `mh2`, as
   they were in the download. Then use **Create movie table** on the Game archive page.
6. **A black window, or the game runs slowly.** Turn anti-aliasing down and high resolution off, and update your graphics
   driver (it needs Vulkan 1.2). If the graphics can't start at all, the log says "running without graphics". It
   needs a real graphics driver: one that draws with the processor (Mesa's lavapipe, for instance) is not enough.
   If the game closes and says that the graphics driver was started again, start it once more: what you saved in the game
   is safe. If it happens often, try a newer graphics driver.
7. **No sound, or the sound stutters.** Check that **Mute** is off and that no other program is holding on to your sound
   device. If OpenMH2 couldn't open it, the log says "no sound device". At the end of a session the log also counts how
   often the sound ran dry.
8. **The gamepad does nothing.** Open the launcher's Controller page: it names the gamepad that plays. If it says "none
   found", see "Your gamepad and the menus" in section 5.
9. **A save state won't load.** The line on the screen says why: another version, or another setting. Put the setting
   back, or make a new save state.
10. **A translation pack is refused.** The Content page's **Pack check** says "not usable", and the line at the
   bottom says why: a `pack.ini` that is not well-formed, a character map that is not there, a line of `text.tsv`
   (it names the line), or a file that cannot be read. Fix the file, or choose another pack, or **Off**. The author's
   tool `textpack.py check PACK` says every fault at once ([the translation pack guide](translation-packs.md), section 3.4).
11. **A setting does nothing.** If you gave it on the command line too, that one wins. Otherwise look for a typo in
    `mh2.ini`: the log names the lines OpenMH2 didn't understand.
12. **Starting over.** Copy your memory cards (the `cards` folder) and `mh2.ini` somewhere safe first. Then move the
    user data folder away. The next start is a first start, and the launcher makes the game archive again from your
    disc. To save yourself that step, leave `mh2-disc.arc` and `mh2-movies.txt` where they are.

**Reporting a problem.** Open an issue and tell us what you did and what you expected, and which system, graphics card and
driver you have. Add the `mh2.log` of that session (it holds folder names from your PC, so read it before you post it) and
your `mh2.ini`. Never attach the game archive, `mh2-core`, a memory card, a save state or saved textures.

## 9. Licences and credits

OpenMH2's own work is CC0 1.0. The game's code, data and text are Capcom's, and the project claims no rights in
them. The program uses SDL3 (zlib licence), paraLLEl-GS (LGPL-3.0-or-later; it is loaded at run time so that you
can replace it), FFmpeg (LGPL, shared libraries), stb (public domain or MIT), zlib, newlib and fdlibm (their own
notices), two of PCSX2's PS2 math routines (GPL-3.0-or-later; they are built into `mh2-core`, which you build on
your PC) and the Noto Sans font (SIL Open Font License 1.1). `THIRD_PARTY.txt` lists them with their licences.
Credit to PCSX2 for providing a solution for better emulating the PS2's math on PCs. The README says how the project was made, including the help of an AI model. Monster Hunter is a trademark of Capcom.
This project is not affiliated with or endorsed by Capcom.
