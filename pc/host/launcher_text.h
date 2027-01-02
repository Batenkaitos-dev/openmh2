/*
 * Every string the launcher and --help show, in one table (the launcher design, decision 8): English in v1, the table
 * a Japanese version replaces. The settings table (settings.c) names a setting's label, help and choices by these ids.
 * Texts of the development build's options are listed apart, so that the release holds none of them.
 */
#ifndef MH2_LAUNCHER_TEXT_H
#define MH2_LAUNCHER_TEXT_H

/* The hunter selection's question and notices, drawn inside the game (pc/core/pal_ask.c): the core's, not in the host's table. */
#define ATEXTS(X) \
    X(T_FQ_TITLE, "This hunter wears Frontier equipment") \
    X(T_FQ_BODY, "The expansion is off. If you continue, this hunter's Frontier armor is removed and a Frontier weapon is replaced with a starter Sword and Shield. You get everything back when you play with the expansion on.") \
    X(T_FQ_HOW, "To change equipment first, turn the expansion on in the launcher.") \
    X(T_FQ_BACK, "Back") \
    X(T_FQ_GO, "Continue") \
    X(T_FN_TITLE, "Frontier equipment") \
    X(T_FN_BEFORE, "The equipment file was damaged or missing. The previous save's file was used, so your latest gear may be missing.") \
    X(T_FN_DAMAGED, "The equipment file is damaged and there is no backup. Some equipment can't be shown. The file is still in your memory cards folder.") \
    X(T_FN_FULL, "Your box is full. %d item(s) didn't fit. Make room, save, and load again.") \
    X(T_FN_MISSING, "%d item(s) aren't in the Frontier content on this PC. They come back once it includes them.") \
    X(T_FN_OK, "OK")

#define LTEXTS(X) \
    X(T_NONE, "") \
    /* settings: label, help */ \
    X(T_ARCHIVE, "Game archive") \
    X(T_ARCHIVE_H, "Default: mh2-disc.arc, next to mh2 or in the user data folder.") \
    X(T_MEMCARD, "Card from an earlier version") \
    X(T_MEMCARD_H, "Import it on the Memory cards page.") \
    X(T_CARDS, "Memory cards folder") \
    X(T_CARDS_H, "Default: the cards folder in the user data folder.") \
    X(T_CARD1, "Memory card, slot 1") \
    X(T_CARD1_H, "") \
    X(T_CARD2, "Memory card, slot 2") \
    X(T_CARD2_H, "") \
    X(T_FULLSCREEN, "Fullscreen") \
    X(T_FULLSCREEN_H, "Toggle in game with F11 or Alt+Enter.") \
    X(T_MUTE, "Mute") \
    X(T_MUTE_H, "") \
    X(T_VSYNC, "V-Sync") \
    X(T_VSYNC_H, "Prevents screen tearing. Auto: fullscreen only.") \
    X(T_SSAA, "Anti-aliasing") \
    X(T_SSAA_H, "Smooths jagged edges. Higher is smoother but more resource intensive.") \
    X(T_SSAA_SHOWN, "off|2x|4x|8x|16x") \
    X(T_SSAA_RULE, "1 (off), 2, 4, 8 or 16") \
    X(T_HIRES, "High resolution") \
    /* The next three texts are public: the owner approves them before a release carries them. */ \
    X(T_HIRES_H, "Higher is sharper but more resource intensive. Also raises anti-aliasing.") \
    X(T_HIRES_SHOWN, "off|2x|4x") \
    X(T_HIRES_RULE, "off, on (2x), 2 or 4") \
    X(T_SCALING, "Image scaling") \
    X(T_SCALING_H, "Sharp is heavy on the CPU at 4x. Whole numbers adds black borders.") \
    X(T_SCALING_SHOWN, "Smooth|Sharp|Whole numbers") \
    X(T_SHARPNESS, "Sharpness") \
    X(T_SHARPNESS_H, "For Sharp scaling. High can leave halos around edges.") \
    X(T_SHARPNESS_SHOWN, "Low|Medium|High") \
    X(T_RENDERER, "Renderer") \
    X(T_RENDERER_H, "New is lighter on your graphics card, but still in testing.") \
    X(T_RENDERER_SHOWN, "Standard|New (testing)") \
    X(T_GPU, "Graphics card") \
    X(T_GPU_H, "Automatic uses your dedicated card if you have one.") \
    X(T_GPU_AUTO, "Automatic") \
    X(T_GPU_ABSENT, "%s (not found)") \
    X(T_GPU_NONE, "none found") \
    X(T_GPU_NONE_H, "The game needs a graphics card with Vulkan. Update your graphics driver.") \
    X(T_WIDESCREEN, "Widescreen") \
    X(T_WIDESCREEN_H, "16:9. Movies stay 4:3.") \
    X(T_WIDESCREEN_HUD, "Widescreen HUD") \
    X(T_WIDESCREEN_HUD_H, "Corners moves the HUD to the edges of the screen.") \
    X(T_WIDESCREEN_HUD_SHOWN, "Centered|Corners") \
    X(T_OFFLINE_HUB, "Offline Dundorma") \
    X(T_OFFLINE_HUB_H, "Visit Dundorma offline through the village gate. Play its quests and raise your Hunter Rank.") \
    X(T_TEXDUMP, "Dump textures") \
    X(T_TEXDUMP_H, "Saves textures as PNG files while you play, for making texture packs.") \
    X(T_TEXPACKS, "Use texture packs") \
    X(T_TEXPACKS_H, "Turn packs on or off on the Content page.") \
    X(T_TEXMB, "Texture cache (MB)") \
    X(T_TEXMB_H, "16 to 16384 MB, default 1024. Uses up to this much RAM and VRAM.") \
    X(T_TEXPRE, "Preload texture packs") \
    X(T_TEXPRE_H, "Loads packs before the game starts, so textures don't pop in. Limited by the texture cache.") \
    X(T_TEXTPACK, "Translation pack") \
    X(T_TEXTPACK_H, "The folder name of a pack in text_packs, or off.") \
    X(T_TEXTURES, "Textures folder") \
    X(T_TEXTURES_H, "Texture packs and dumped textures.") \
    X(T_USBKB, "Keyboard text input") \
    X(T_USBKB_H, "Type names and chat on your keyboard.") \
    X(T_TOGGLE, "Typing key") \
    X(T_TOGGLE_H, "Switches your keyboard between typing and playing.") \
    X(T_KEY_YEN, "Yen key") \
    X(T_KEY_RO, "Ro key") \
    X(T_KEY_HENKAN, "Henkan key") \
    X(T_KEY_MUHENKAN, "Muhenkan key") \
    X(T_KEY_KANA, "Kana key") \
    X(T_KEY_ZENKAKU, "Zenkaku key") \
    X(T_KEY_H, "") \
    X(T_KEYS_NOTE, "Change keys in mh2.ini. none turns a key off.") /* once on each page of keys */ \
    X(T_SKEY_SAVE, "Save state key") \
    X(T_SKEY_SAVE_H, "Not during movies or while typing.") \
    X(T_SKEY_LOAD, "Load state key") \
    X(T_SKEY_LOAD_H, "States from another version or with other settings won't load.") \
    X(T_SKEY_NEXT, "Next slot key") \
    X(T_SKEY_NEXT_H, "") \
    X(T_SKEY_PREV, "Previous slot key") \
    X(T_SKEY_PREV_H, "") \
    X(T_STATES, "Save states folder") \
    X(T_STATES_H, "Ten slots. Save states contain game data, so don't share them.") \
    X(T_LAUNCHER, "Always show launcher") \
    X(T_LAUNCHER_H, "When off, start mh2 with --launcher to open it (Windows: hold Shift).") \
    X(T_BIND, "Key and button bindings") \
    X(T_BIND_H, "Set in mh2.ini. Example: key.cross = Space, pad.l2 = lefttrigger. none leaves a button empty.") \
    X(T_OLD_ORIG, "is a setting of an earlier version and is not used now: OpenMH2 reads the game archive only") \
    X(T_OLD_ANYCORE, "is a setting of an earlier version and is not used now") \
    X(T_DEFAULT, "(default)") \
    /* the launcher's pages */ \
    X(T_TITLE, "OpenMH2") \
    X(T_TITLE_SUB, "for Monster Hunter 2 (Dos)") \
    X(T_PLAY, "Play") \
    X(T_PLAY_H, "") \
    X(T_PICTURE, "Graphics") \
    X(T_PICTURE_H, "") \
    X(T_HEAD_PICTURE, "GRAPHICS") \
    X(T_GAME, "Game") \
    X(T_GAME_H, "Changes apply the next time you start the game.") \
    X(T_HEAD_GAME, "GAME") \
    X(T_FOLDERS, "Folders and logs") \
    X(T_FOLDERS_H, "") \
    X(T_HEAD_FOLDERS, "FOLDERS AND LOGS") \
    X(T_QUIT, "Quit") \
    X(T_QUIT_H, "") \
    X(T_BACK, "Back") \
    X(T_BACK_H, "") \
    X(T_DEFAULTS, "Defaults") \
    X(T_DEFAULTS_H, "Resets this page.") \
    X(T_SKIP, "Skip launcher") \
    X(T_SKIP_H, "To open it again, start mh2 with --launcher (Windows: hold Shift).") \
    X(T_CMDLINE, "(command line)") \
    X(T_FASTLOAD, "Fast loading") \
    X(T_FASTLOAD_H, "Shortens loading screens.") \
    X(T_PZKEYS, "Save state, pause and speed keys") \
    X(T_PZKEYS_H, "") \
    X(T_HEAD_PZKEYS, "SAVE STATE, PAUSE AND SPEED KEYS") \
    X(T_PZ_PAUSE, "Pause key") \
    X(T_PZ_PAUSE_H, "") \
    X(T_PZ_STEP, "Frame advance key") \
    X(T_PZ_STEP_H, "While paused. Hold to keep going.") \
    X(T_PZ_FAST, "Fast-forward key") \
    X(T_PZ_FAST_H, "Hold. Sound is off while fast-forwarding.") \
    X(T_PZ_CAP, "Fast-forward speed") \
    X(T_PZ_CAP_H, "2, 3, 4, 6 or 8 times normal speed. none: no limit.") \
    X(T_FREECAM, "Cameras") \
    X(T_FREECAM_H, "Freecam, photos and camera settings.") \
    X(T_HEAD_FCKEYS, "CAMERAS") \
    X(T_FCK_TOGGLE, "Freecam key") \
    X(T_FCK_TOGGLE_H, "WASD, Q and E to move, mouse to look, wheel for speed, Space to pause, P for a photo, Esc to exit.") \
    X(T_FCK_FWD, "Move forward") \
    X(T_FCK_BACK, "Move back") \
    X(T_FCK_LEFT, "Move left") \
    X(T_FCK_RIGHT, "Move right") \
    X(T_FCK_DOWN, "Move down") \
    X(T_FCK_UP, "Move up") \
    X(T_FCK_RESET, "Reset camera") \
    X(T_FCK_NARROW, "Zoom in") \
    X(T_FCK_WIDE, "Zoom out") \
    X(T_FCK_HOLD, "Hold") \
    X(T_FCK_PAUSE, "Pause key") \
    X(T_FCK_PAUSE_H, "Pauses the game while the freecam keeps moving.") \
    X(T_FCK_PHOTO, "Photo key") \
    X(T_FCK_PHOTO_H, "Saved in the photos folder.") \
    X(T_FCK_HIDE, "Hide HUD key") \
    X(T_FCK_HIDE_H, "") \
    X(T_PICS, "Photos folder") \
    X(T_PICS_H, "") \
    X(T_FCK_STEP, "Frame advance key") \
    X(T_FCK_STEP_H, "While paused.") \
    X(T_FCK_H, "") \
    X(T_FCOTHER, "Movement keys") \
    X(T_FCOTHER_H, "WASD to move, Q and E down and up, Shift faster, Ctrl slower, Z and X zoom, R resets, Tab gives the controller back to the game, Esc exits.") \
    /* the content page */ \
    X(T_CONTENT, "Content") \
    X(T_CONTENT_H, "Texture packs and translations.") \
    X(T_HEAD_CONTENT, "CONTENT") \
    X(T_CONTENT_SUM_OFF, "texture packs off") \
    X(T_CONTENT_SUM_NONE, "no texture packs") \
    X(T_CONTENT_SUM, "%d of %d texture packs on") \
    X(T_PACKS_NONE, "No texture packs") \
    X(T_PACKS_NONE_H, "A pack is a folder of PNG files. Put it in the packs folder.") \
    X(T_PACK_FILE1, "1 file") \
    X(T_PACK_FILES, "%s files") \
    X(T_PACK_NOFILES, "no files") \
    X(T_PACK_BY, "by %s") \
    X(T_PACK_MISSING, "folder missing") \
    X(T_PACK_NOKEY, "rename the folder") \
    X(T_PACK_H, "If two packs change the same texture, the higher one is used.") \
    X(T_PACK_MISSING_H, "This pack's folder is missing.") \
    X(T_PACK_NOKEY_H, "Always on, because its folder name can't be saved in mh2.ini. Remove any =, # or ;, a leading [, and spaces at either end.") \
    X(T_PACK_MORE, "%d more packs, not shown") \
    X(T_PACK_MORE_H, "Only the first 40 packs are listed.") \
    X(T_PACK_ON, "Turn on") \
    X(T_PACK_OFF, "Turn off") \
    X(T_PACK_UP, "Move up") \
    X(T_PACK_DOWN, "Move down") \
    X(T_PACK_FORGET, "Remove from list") \
    X(T_CONTENT_PACKS, "Content packs") \
    X(T_CONTENT_NONE, "none installed") \
    X(T_CONTENT_PACKS_H, "None available yet.") \
    X(T_OPEN_PACKS, "Open packs folder") \
    X(T_OPEN_PACKS_H, "") \
    X(T_PACKS_NOFOLDER, "(no folder)") \
    X(T_TP_OFF, "Off") \
    X(T_TP_NONE, "none installed") \
    X(T_TP_NONE_H, "OpenMH2 doesn't include translations. Put a translation pack in the text_packs folder.") \
    X(T_TP_H, "Save states made with a pack only load with that pack.") \
    X(T_TP_CHECK, "Pack check") \
    X(T_TP_OKV, "OK") \
    X(T_TP_BADV, "not usable") \
    X(T_TP_OK_H, "") \
    X(T_TP_BAD_H, "%s Choose another pack or Off.") \
    X(T_TP_SKIP, "Packs not listed") \
    X(T_TP_SKIPV, "%d: rename them") \
    X(T_TP_SKIP_H, "Their folder names contain #, ; or spaces at either end. Rename them.") \
    X(T_OPEN_TPACKS, "Open translation packs folder") \
    X(T_OPEN_TPACKS_H, "") \
    X(T_CONTENT_SUM_TP, "translation on") \
    X(T_CONTENT_SUM_TPBAD, "translation refused") \
    X(T_PLAY_TPBAD, "%s Choose another pack or Off on the Content page.") \
    X(T_FCIN, "Freecam input") \
    X(T_FCIN_H, "neutral: the game gets no input. pad: your gamepad still controls the game.") \
    X(T_FCSPEED, "Freecam speed") \
    X(T_FCSPEED_H, "Default 400. The mouse wheel changes it in the freecam.") \
    X(T_FCPAD, "Freecam on L3 + R3") \
    X(T_FCPAD_H, "Press both sticks to toggle the freecam. Adds 60 ms of delay to pressing one stick.") \
    X(T_CAMSTICK, "Right stick camera") \
    X(T_CAMSTICK_H, "The right stick also attacks. hold: camera only while holding L3. on: always camera.") \
    X(T_CAMSMOOTH, "Modern camera") \
    X(T_CAMSMOOTH_H, "Needs Right stick camera. Save states made with it need it on.") \
    X(T_FCTL, "Frontier controls") \
    X(T_FCTL_CAM, "on (Frontier controls)") \
    X(T_FCTL_H, "Attacks on the face buttons, camera on the right stick. Turns on Modern camera.") \
    X(T_MSTICK, "Left stick in menus") \
    X(T_MSTICK_H, "") \
    X(T_GAMEPAD, "Gamepad") \
    X(T_GAMEPAD_H, "First found uses the first gamepad your PC detects.") \
    X(T_CONTROLLER, "Controller") \
    X(T_CONTROLLER_H, "") \
    X(T_HEAD_CONTROLLER, "CONTROLLER") \
    X(T_GP_FIRST, "First found") \
    X(T_GP_NONE, "none found") \
    X(T_GP_NONE_H, "You can connect one at any time. On the keyboard, the arrow keys are the D-pad.") \
    X(T_GP_ABSENT, "%s (not connected)") \
    X(T_PG_MENUS, "Menus") \
    X(T_PG_MENUS_H, "") \
    X(T_GP_DPAD, "D-pad") \
    X(T_GP_DPAD_STICK, "D-pad or left stick") \
    X(T_PG_CONFIRM, "Confirm") \
    X(T_PG_CONFIRM_H, "This Japanese game confirms with Circle.") \
    X(T_PG_BACK_H, "") \
    X(T_GP_CIRCLE, "Circle") \
    X(T_GP_CROSS, "Cross") \
    X(T_GP_SOUTH, "bottom button") \
    X(T_GP_EAST, "right button") \
    X(T_GP_WEST, "left button") \
    X(T_GP_NORTH, "top button") \
    X(T_GP_OTHER, "another button") \
    X(T_GP_NOBTN, "not a gamepad button") \
    X(T_GP_LETTER, " (%s)") \
    X(T_PG_CAMERA, "Camera") \
    X(T_PG_CAMERA_H, "For the right stick, see Game, Cameras, Camera settings.") \
    X(T_GP_CAM_RS, "right stick") \
    X(T_GP_CAM_HOLD, "D-pad, right stick on hold") \
    X(T_PG_BUTTONS, "Buttons") \
    X(T_CAMPAGE, "Camera settings") \
    X(T_CAMPAGE_H, "") \
    X(T_HEAD_CAMSTICK, "CAMERA SETTINGS") \
    X(T_CAMSTICK_BTN, "Camera button") \
    X(T_CAMSTICK_BTN_H, "For hold: l3, select, l2 or r2. Set in mh2.ini.") \
    X(T_CAMSTICK_WHICH, "Camera stick") \
    X(T_CAMSTICK_WHICH_H, "right or left. Set in mh2.ini.") \
    X(T_CAMSTICK_INV, "Invert camera stick") \
    X(T_CAMSTICK_INV_H, "x: left and right. y: up and down. xy: both. Leave the game's own Camera operation option at NORMAL.") \
    X(T_CAMSTICK_SPEED, "Camera stick speed") \
    X(T_CAMSTICK_SPEED_H, "100 matches the D-pad.") \
    X(T_JKEYS, "Japanese keyboard keys") \
    X(T_JKEYS_H, "Keys that replace the extra ones on a Japanese keyboard.") \
    X(T_HEAD_JKEYS, "JAPANESE KEYBOARD KEYS") \
    X(T_OPEN_DATA, "Open user data folder") \
    X(T_OPEN_DATA_H, "Memory cards, settings and log.") \
    X(T_OPEN_LOGS, "Open logs folder") \
    X(T_OPEN_LOGS_V, "(log and crash dumps)") \
    X(T_OPEN_LOGS_H, "Useful for bug reports.") \
    X(T_SHOW_LOG, "Show last log") \
    X(T_SHOW_LOG_H, "") \
    X(T_LOG_LINES, "mh2.log, %d lines") \
    X(T_NO_LOG, "(no log yet)") \
    X(T_SETTINGS_FILE, "Settings file") \
    X(T_SETTINGS_FILE_H, "Lines you add yourself are kept.") \
    X(T_NONE_SET, "(none)") \
    X(T_HEAD_LOG, "LAST LOG") \
    X(T_LOG_KEYS, "Up, Down, PageUp, PageDown: scroll. Cancel: back.") \
    X(T_PAD_HINT, "Right button: choose. Bottom button: back.") \
    X(T_SAVE_Q, "Save changes?") \
    X(T_YES, "Yes") \
    X(T_NO, "No") \
    X(T_OK, "OK") \
    X(T_SAVE_FAIL, "Couldn't save mh2.ini") \
    X(T_PLAY_ANYWAY, "Play anyway") \
    X(T_OPEN_FAIL, "Couldn't open the folder.") \
    X(T_SUM_DEFAULTS, "defaults") \
    X(T_SUM_SSAA, "anti-aliasing %s") \
    X(T_SUM_RENDERER, "new renderer") \
    X(T_SUM_HIRES, "high resolution") \
    X(T_SUM_HIRES4, "high resolution 4x") /* (public text: the owner approves it) */ \
    X(T_SUM_FULLSCREEN, "fullscreen") \
    X(T_SUM_SHARP, "sharp scaling") \
    X(T_SUM_WHOLE, "whole-number scaling") \
    X(T_SUM_WIDE_ON, "widescreen on") \
    X(T_SUM_WIDE_OFF, "widescreen off") \
    X(T_SUM_KEYBOARD, "keyboard text input on") \
    X(T_SUM_SEE, "see the page") \
    X(T_SUM_OFFLINE_HUB, "Offline Dundorma") \
    /* the game archive */ \
    X(T_DISC, "Game archive") \
    X(T_DISC_H, "Made from your own copy of the Japanese game (SLPM-66280).") \
    X(T_HEAD_DISC, "GAME ARCHIVE") \
    X(T_CARDS_PAGE_H, "") \
    X(T_FREE, "Free space") \
    X(T_FREE_H, "The archive needs about 2.7 GB.") \
    X(T_ARC, "Status") \
    X(T_ARC_READY, "ready") \
    X(T_ARC_MISSING, "missing") \
    X(T_ARC_BAD, "wrong version") \
    X(T_ARC_NOTABLE, "movie table missing") \
    X(T_ARC_SUM_READY, "ready (%d files)") \
    X(T_ARC_FILE, "File") \
    X(T_ARC_SIZE, "Size (checked)") \
    X(T_ARC_SIZE_V, "%s, %d files") \
    X(T_ARC_SIZE_H, "") \
    X(T_ARC_MISSING_H, "Create it from a disc image or a folder with the disc's files.") \
    X(T_ARC_BAD_H, "Create it again from your copy of the game.") \
    X(T_ARC_NOTABLE_H, "Keeps movies in sync. Takes about a minute to create.") \
    X(T_MAKE_ISO, "Create from disc image...") \
    X(T_MAKE_ISO_AGAIN, "Create again from disc image...") \
    X(T_MAKE_DIR, "Create from folder...") \
    X(T_MAKE_DIR_AGAIN, "Create again from folder...") \
    X(T_MAKE_ISO_H, "Your disc image (.iso).") \
    X(T_MAKE_DIR_H, "The folder with SYSTEM.CNF in it.") \
    X(T_MAKE_TABLE, "Create movie table") \
    X(T_MAKE_TABLE_H, "Takes about a minute.") \
    X(T_CHOOSE_ARC, "Choose another archive...") \
    X(T_CHOOSE_ARC_H, "") \
    X(T_PLAY_NOARC, "Game archive missing. Open Game archive on the Home page.") \
    X(T_PLAY_NOARC_BAD, "The game archive doesn't work with this version. Open Game archive on the Home page.") \
    X(T_PLAY_NOARC_NOTABLE, "Movie table missing. Open Game archive on the Home page.") \
    X(T_BANNER, "Game archive missing. Open Game archive.") \
    X(T_BANNER_BAD, "The game archive doesn't work with this version. Open Game archive.") \
    X(T_BANNER_NOTABLE, "Movie table missing. Open Game archive.") \
    X(T_ARC_BADFILE, "That file isn't a game archive for this version.") \
    X(T_MAKING, "CREATING GAME ARCHIVE") \
    X(T_MK_READING, "Reading   %s") \
    X(T_MK_STAGE_SIZE, "Preparing...") \
    X(T_MK_FILE_OF, "File %d of %d   %s") \
    X(T_MK_CHECKING, "Checking files against the NTSC-J disc") \
    X(T_MK_MOVIE_OF, "Movie table: %d of %d") \
    X(T_MK_MOVIES_NOTE, "Only needed once.") \
    X(T_MK_STEP, "Step %d of 2") \
    X(T_MK_CANCEL, "Cancel") \
    X(T_MK_CANCEL_H, "") \
    X(T_MK_DONE, "Game archive ready") \
    X(T_MK_DONE_V, "%s, %d files, checked") \
    X(T_MK_CONTINUE, "Continue") \
    X(T_MK_CONTINUE_H, "") \
    X(T_MK_FAILED, "Couldn't create the game archive") \
    X(T_MK_BADSUM, "%s doesn't match the NTSC-J disc. Wrong version or damaged copy.") \
    X(T_MK_SHORT, "%s is too short. The copy is damaged or incomplete.") \
    X(T_MK_MISSING, "%s is missing from %s. This isn't a complete NTSC-J disc.") \
    X(T_MK_NODISC, "No disc image (.iso) or disc files (SYSTEM.CNF) in %.*s.") \
    X(T_MK_NOTDISC, "%.*s isn't a disc image or folder.") \
    X(T_MK_SIZE, "%s has the wrong size. Wrong version or damaged copy.") \
    X(T_MK_NOTISO, "Can't read %s. It must be a standard PS2 .iso (ISO 9660, 2048-byte sectors).") \
    X(T_MK_NOTONDISC, "%s isn't on this disc image. This isn't the NTSC-J disc.") \
    X(T_MK_LAYOUT, "%s has the wrong size or position. This is another version of the game.") \
    X(T_MK_TAIL, "The end of %s doesn't match the NTSC-J disc. Wrong version or damaged copy.") \
    X(T_MK_READ, "Couldn't read %s (%s)") \
    X(T_MK_WRITE, "Couldn't write the game archive in %s (%s). The disk may be full.") \
    X(T_MK_OPEN, "Couldn't open %s (%s)") \
    X(T_MK_OTHER, "Couldn't create the game archive: %s") \
    X(T_MK_NOTABLE, "Game archive created, but not the movie table: %s") \
    X(T_MK_SPACE, "Not enough space. The archive needs %s, but %s only has %s free. Free up space or set archive = FILE in mh2.ini.") \
    X(T_MK_NOSPACE_FOLDER, "No folder to save the game archive in.") \
    /* the memory cards */ \
    X(T_CARDS_PAGE, "Memory cards") \
    X(T_HEAD_CARDS, "MEMORY CARDS") \
    X(T_PORT1, "Slot 1") \
    X(T_PORT2, "Slot 2") \
    X(T_PORT1_H, "") \
    X(T_PORT2_H, "") \
    X(T_CARD_NONE, "none") \
    X(T_CARD_NEW, "%s (new)") \
    X(T_CARD_INFO, "%s, %s") \
    X(T_CARD_INUSE, "in use") \
    X(T_CARD_ROW_H, "Choose it in a slot above to use it.") \
    X(T_CARD_MORE, "(%d more in the folder)") \
    X(T_NEWCARD, "New card...") \
    X(T_NEWCARD_H, "Created when the game first starts with it.") \
    X(T_IMPORT, "Import cards from an earlier version...") \
    X(T_IMPORT_H, "Copies your cards. The old files stay where they are, and nothing is overwritten.") \
    X(T_IMPORT_NONE, "(none found)") \
    X(T_IMPORT_NONE_H, "Checked the memcards folder in the user data folder and memcard1 and memcard2 in mh2.ini.") \
    X(T_IMPORT_DONE, "%d card(s) imported. %d already there.") \
    X(T_IMPORT_FAIL, "Couldn't copy a card. See the log.") \
    X(T_OPEN_CARDS, "Open memory cards folder") \
    X(T_OPEN_CARDS_H, "") \
    X(T_NO_CARDS_DIR, "(no folder)") \
    X(T_HEAD_NEWCARD, "NEW MEMORY CARD") \
    X(T_NC_NAME, "Name") \
    X(T_NC_NAME_H, ".ps2 is added for you.") \
    X(T_NC_PORT, "Slot") \
    X(T_NC_PORT_H, "") \
    X(T_NC_MAKE, "Create card") \
    X(T_NC_MAKE_H, "") \
    X(T_NC_BAD, "%s can't be used as a name. Don't use folders or .journal, .tmp, .bak or .lock.") \
    X(T_NC_EXISTS, "%s already exists. Choose it in a slot instead.") \
    X(T_NC_FIXED, "Slot %d is set on the command line.") \
    /* the game, built from the player's game archive with the kit */ \
    X(T_BUILD, "BUILDING THE GAME") \
    X(T_BD_INTRO, "OpenMH2 builds the game from your game archive. This happens once, and again after updates.") \
    X(T_BD_STEP, "Step %d of %d: %s") \
    X(T_BD_START, "Starting") \
    X(T_BD_NOTE, "Takes 5 to 15 minutes. Keep this window open.") \
    X(T_BD_CANCEL, "Cancel") \
    X(T_BD_CANCEL_H, "You can build it later from the Home page.") \
    X(T_BD_STOPPING, "Stopping...") \
    X(T_BD_DONE, "Game built") \
    X(T_BD_DONE_V, "") \
    X(T_BD_FAILED, "Build failed") \
    X(T_BD_AGAIN, "Try again") \
    X(T_BD_LOGS, "Open logs folder") \
    X(T_BD_LATER, "Later") \
    X(T_GAMEPROG, "Build the game") \
    X(T_GAMEPROG_H, "Builds the game from your game archive. Needed once, and again after updates.") \
    X(T_GP_READY, "built") \
    X(T_GP_NOT, "not built yet") \
    X(T_PLAY_NOCORE, "The game isn't built yet. Choose \"Build the game\" first.") \
    /* the first start */ \
    X(T_HEAD_FIRST, "FIRST-TIME SETUP") \
    X(T_FIRST_STEP, "Step %d of %d: %s") \
    X(T_FIRST_BUILD, "Building the game") \
    X(T_FIRST_1, "Your game files") \
    X(T_FIRST_2, "Creating the game archive") \
    X(T_FIRST_3, "Your save") \
    X(T_FIRST_1_H, "You need your own copy of Monster Hunter 2 (Dos) for PS2 (Japanese, SLPM-66280): a disc image (.iso) or a folder with its files.") \
    X(T_FIRST_USE, "Use the %s") \
    X(T_FIRST_USE_ISO, "disc image") \
    X(T_FIRST_USE_DIR, "folder") \
    X(T_FIRST_USE_H, "Found on your PC.") \
    X(T_FIRST_LATER, "Set up later") \
    X(T_FIRST_LATER_H, "") \
    X(T_FIRST_3_H, "Start fresh or import memory cards from an earlier version.") \
    X(T_FIRST_NEWCARD, "New memory card") \
    X(T_FIRST_NEWCARD_H, "") \
    X(T_FIRST_IMPORT, "Import memory cards") \
    X(T_FIRST_FINISH, "Go to Home page") \
    /* choices */ \
    X(T_CH_FLAG, "off|on") \
    X(T_CH_VSYNC, "auto|on|off") \
    /* options that are not settings: help */ \
    X(T_O_CONFIG, "Use this settings file instead of the usual mh2.ini.") \
    X(T_O_SET, "Changes one setting for this start only, for example --set ssaa=4 (up to 32 times).") \
    X(T_O_CORE, "Use this game program (default: mh2-core next to mh2).") \
    X(T_O_NOWINDOW, "Runs without a window or launcher (for tests and automation).") \
    X(T_O_GSOFF, "Turns graphics off: nothing is drawn (for tests).") \
    X(T_O_FAST, "Runs the game as fast as it can instead of at normal speed (for tests).") \
    X(T_O_NOCARD, "No memory card in slot 1.") \
    X(T_O_QUITAFTER, "Quits after N display refreshes (two for each game frame, about 60 a second), for tests.") \
    X(T_O_IMPORTCARD, "Copies a memory card file into the memory cards folder, then quits.") \
    X(T_O_LOGFILE, "Writes the log to this file.") \
    X(T_O_LAUNCHER, "Shows the launcher, even if mh2.ini turns it off.") \
    X(T_O_NOLAUNCHER, "Starts the game without showing the launcher.") \
    X(T_O_HELP, "Shows this help.") \
    X(T_O_REST, "Everything after -- is passed to the game program (mh2-core).") \
    X(T_O_MEMCARD1, "Use this memory card file in slot 1 (an option of mh2-core).") \
    X(T_O_MEMCARD2, "Use this memory card file in slot 2 (an option of mh2-core).") \
    X(T_O_ARCHIVE, "The game archive file.") \
    /* the frame rate (the picture page's row) */ \
    X(T_FPS, "Frames per second") \
    X(T_FPS_H, "30 is the original. Higher is smoother; game speed stays the same. 120 and 144 need at least 8 CPU threads.") \
    X(T_FPS_RULE, "30, 60, 120 or 144") \
    X(T_SUM_FPS, "%s frames per second")
































































enum {
#define X(id, s) id,
    LTEXTS(X)



#undef X
    T_COUNT
};

extern const char *const g_text[T_COUNT];
#define TX(id) g_text[id]

#endif
