OpenMH2: Monster Hunter 2 (Dos) on your PC
==========================================

OpenMH2 lets you play Monster Hunter 2 (Dos) on your PC. It is a fully native port, built from the ground up: the game's
own source code is compiled for your PC, and nothing emulates a PS2. This folder holds the program only, and none of the
game. You need your own copy of Monster Hunter 2 (Dos), the Japanese PS2 game (disc SLPM-66280), as a disc image (.iso)
or as a folder with its files. Nothing is downloaded, and nothing is sent anywhere.

What you need
  - Windows 11 (64-bit), or 64-bit Linux (glibc 2.35 or newer, libstdc++, zlib and zstd, and support for 32-bit programs,
    which every ordinary distribution has).
  - A graphics card and driver with Vulkan 1.2.
  - About 3 GB of free disk space for the game's files, and 2.5 GB more while the first setup runs.
  - Nothing else to install: everything OpenMH2 needs is in this folder.

First steps
  1. Unpack this folder somewhere you can write to (your Documents folder, not Program Files), and run mh2 (mh2.exe on
     Windows). You can use a gamepad, the keyboard or the mouse.
  2. The launcher opens on the first-time setup. Choose your disc image or folder.
  3. The launcher copies your disc into one file, the game archive (2.7 GB, about a minute).
  4. It builds the game on your PC (5 to 15 minutes) and shows how far it is. You can do other things in the meantime,
     but keep the window open. If it stops, the launcher says why and lets you try again.
  5. Start a new memory card, or bring your cards from an earlier version.
  Then press Play. You do this once, and you don't need your disc afterwards.

Where your files go
  Your memory cards, save states, photos and logs, the game archive and the built game are in the user data folder:
  %APPDATA%\mh2-decomp\mh2 on Windows, ~/.local/share/mh2-decomp/mh2 on Linux. The launcher's "Folders and logs" page opens
  it. Nothing is written to the folder you unpacked. To remove OpenMH2, delete both folders (copy your memory cards
  somewhere safe first if you want to keep them).

If something goes wrong
  The launcher says what happened. For more, look in the user data folder: build.log is about building the game, and
  mh2.log is about playing it. On Windows, if the build stops at once, the usual reason is a virus scanner that blocks its
  tools: allow this folder and try again.

Updates
  Unpack the new version anywhere and run it. The launcher sees that the game was built by an older version: choose
  "Build the game" to build it again. Your saves and settings stay, and it doesn't ask for your disc.

Making a translation
  The kit's Python runs the translation pack tools (the folder kit/src/tools/pc, textpack*.py): kit/python/bin/python3
  kit/src/tools/pc/textpack.py on Linux, kit\python\python.exe kit\src\tools\pc\textpack.py on Windows. They read the game's
  text from your own copy: "--archive" names the game archive in the user data folder (mh2-disc.arc). When the game is
  built, the launcher also lists the game's own strings in core/strings.tsv in the user data folder (a work file, one string
  a line, for the translator to fill in). docs/translation-packs.md in the project's repository is the author's guide: the
  tools' commands, the pack's files, every message the checker prints, and the limits.
  To use a pack, put its folder in the text_packs folder of the user data folder (the launcher's Content page opens it) and
  choose it there, in "Translation pack": the launcher says whether the game accepts it.

Licences
  The project's own work is public domain (CC0 1.0). The folder "licenses" holds the notices and the source offers of the
  libraries it carries (licenses/SOURCE_OFFER.txt; the graphics and the movie player are LGPL libraries, and the kit carries
  the compiler, Python, CMake and Ninja and, on Linux, glibc, each under its own licence; licenses/COMPONENTS.txt lists
  them). Monster Hunter 2 and its data belong to Capcom.
