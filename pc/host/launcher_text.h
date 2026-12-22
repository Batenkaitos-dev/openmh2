/*
 * Every string the launcher and --help show, in one table (the launcher design, decision 8): English in v1, the table
 * a Japanese version replaces. The settings table (settings.c) names a setting's label, help and choices by these ids.
 * Texts of the development build's options are listed apart, so that the release holds none of them.
 */
#ifndef MH2_LAUNCHER_TEXT_H
#define MH2_LAUNCHER_TEXT_H

#define LTEXTS(X) \
    X(T_NONE, "") \
    /* settings: label, help */ \
    X(T_ARCHIVE, "Game archive") \
    X(T_ARCHIVE_H, "Your game disc, packed into one file. Normally it is mh2-disc.arc, next to mh2 or in the user data folder.") \
    X(T_MEMCARD, "Card from an earlier version") \
    X(T_MEMCARD_H, "A memory card file from an earlier version. The first-time setup offers to bring it in.") \
    X(T_CARDS, "Memory cards folder") \
    X(T_CARDS_H, "Where your memory cards are kept. Normally the cards folder in the user data folder.") \
    X(T_CARD1, "Memory card, slot 1") \
    X(T_CARD1_H, "The card in slot 1, by its file name in the memory cards folder (normally Mcd001.ps2).") \
    X(T_CARD2, "Memory card, slot 2") \
    X(T_CARD2_H, "The card in slot 2, by its file name in the memory cards folder (normally none).") \
    X(T_FULLSCREEN, "Fullscreen") \
    X(T_FULLSCREEN_H, "Starts the game in fullscreen. F11 or Alt+Enter switches while you play.") \
    X(T_MUTE, "Mute") \
    X(T_MUTE_H, "Turns all sound off.") \
    X(T_VSYNC, "V-Sync") \
    X(T_VSYNC_H, "Stops the picture from tearing when things move fast. Auto turns it on in fullscreen only.") \
    X(T_SSAA, "Anti-aliasing") \
    X(T_SSAA_H, "Smooths out jagged edges. Higher numbers look smoother and need a faster graphics card.") \
    X(T_SSAA_SHOWN, "off|2x|4x|8x|16x") \
    X(T_SSAA_RULE, "1 (off), 2, 4, 8 or 16") \
    X(T_HIRES, "High resolution") \
    X(T_HIRES_H, "Draws the game at twice its original resolution (1280x896), for a sharper picture. Anti-aliasing is then at least 4x.") \
    X(T_SCALING, "Picture scaling") \
    X(T_SCALING_H, "How the picture is stretched to fit your screen. Smooth is soft, Sharp brings out more detail, and Whole numbers keeps every pixel a crisp square, with black borders around the picture.") \
    X(T_SCALING_SHOWN, "Smooth|Sharp|Whole numbers") \
    X(T_SHARPNESS, "Sharpness") \
    X(T_SHARPNESS_H, "How crisp the picture is when Picture scaling is set to Sharp. High is the crispest, but it can leave a thin halo along hard edges.") \
    X(T_SHARPNESS_SHOWN, "Low|Medium|High") \
    X(T_WIDESCREEN, "Widescreen") \
    X(T_WIDESCREEN_H, "Shows the game in 16:9, so you see a third more of the world to the sides. The HUD, menus and text keep their shape, and movies stay 4:3.") \
    X(T_OFFLINE_HUB, "Offline Dundorma") \
    X(T_OFFLINE_HUB_H, "Visit Dundorma, the online town, without going online: the village gate takes you there. Play its online quests and raise your Hunter Rank. What you earn is saved to your memory card.") \
    X(T_TEXDUMP, "Dump textures") \
    X(T_TEXDUMP_H, "Saves the game's textures as PNG files while you play, so you can make your own texture pack from them. They go in the dump folder of the textures folder.") \
    X(T_TEXPACKS, "Use texture packs") \
    X(T_TEXPACKS_H, "Shows the textures from your texture packs in place of the game's own. The Content page lists your packs.") \
    X(T_TEXMB, "Texture cache (MB)") \
    X(T_TEXMB_H, "How much memory texture packs may use on your PC, and again on your graphics card (16 to 16384 MB, normally 1024). On your PC it never goes above half of your free memory.") \
    X(T_TEXPRE, "Preload texture packs") \
    X(T_TEXPRE_H, "Loads your texture packs before the game starts, as far as the texture cache has room. When this is off, a texture loads the first time you see it, and the original shows until then.") \
    X(T_TEXTPACK, "Translation pack") \
    X(T_TEXTPACK_H, "off, or the name of a folder in text_packs (in the user data folder) with a translation's files and text. A save state made with a pack loads only with that pack.") \
    X(T_TEXTURES, "Textures folder") \
    X(T_TEXTURES_H, "Where your texture packs and saved textures are kept. Normally the textures folder in the user data folder.") \
    X(T_USBKB, "Keyboard typing") \
    X(T_USBKB_H, "Type names and chat on your own keyboard when the game asks for them. The typing key switches between typing and playing.") \
    X(T_TOGGLE, "Typing key") \
    X(T_TOGGLE_H, "Switches your keyboard between typing and playing. It starts out playing. Change it in mh2.ini, or set it to none for no key.") \
    X(T_KEY_YEN, "Yen key") \
    X(T_KEY_RO, "Ro key") \
    X(T_KEY_HENKAN, "Henkan key") \
    X(T_KEY_MUHENKAN, "Muhenkan key") \
    X(T_KEY_KANA, "Kana key") \
    X(T_KEY_ZENKAKU, "Zenkaku key") \
    X(T_KEY_H, "The key on your keyboard that stands in for this Japanese one. Change it in mh2.ini, or set it to none for no key.") \
    X(T_SKEY_SAVE, "Save state key") \
    X(T_SKEY_SAVE_H, "Saves the game exactly as it is now to the chosen slot. It doesn't work during movies or while you type. Change it in mh2.ini, or set it to none for no key.") \
    X(T_SKEY_LOAD, "Load state key") \
    X(T_SKEY_LOAD_H, "Takes you back to the save state in the chosen slot. One made by another version or with other settings won't load. Change it in mh2.ini, or set it to none for no key.") \
    X(T_SKEY_NEXT, "Next slot key") \
    X(T_SKEY_NEXT_H, "Moves on to the next of your ten save state slots. Change it in mh2.ini, or set it to none for no key.") \
    X(T_SKEY_PREV, "Previous slot key") \
    X(T_SKEY_PREV_H, "Moves back to the slot before, of your ten save state slots. Change it in mh2.ini, or set it to none for no key.") \
    X(T_STATES, "Save states folder") \
    X(T_STATES_H, "Where your ten save state slots are kept. Normally the states folder in the user data folder. A save state holds data from your game, so please don't share it.") \
    X(T_LAUNCHER, "Show the launcher at every start") \
    X(T_LAUNCHER_H, "Off: the game starts straight away. The launcher still opens if the game archive needs fixing, or if you start mh2 with --launcher (on Windows, hold Shift).") \
    X(T_BIND, "Key and button bindings") \
    X(T_BIND_H, "To change a button, add a line to mh2.ini. For example, key.cross = Space puts Cross on the Space bar, and pad.l2 = lefttrigger puts L2 on a gamepad's left trigger. Write none to leave a button empty.") \
    X(T_OLD_ORIG, "is a setting of an earlier version and is not used now: OpenMH2 reads the game archive only") \
    X(T_OLD_ANYCORE, "is a setting of an earlier version and is not used now") \
    X(T_DEFAULT, "(default)") \
    /* the launcher's pages */ \
    X(T_TITLE, "OpenMH2") \
    X(T_TITLE_SUB, "for Monster Hunter 2 (Dos)") \
    X(T_PLAY, "Play") \
    X(T_PLAY_H, "Starts the game with these settings.") \
    X(T_PICTURE, "Graphics") \
    X(T_PICTURE_H, "How the game looks and sounds on your PC. None of this changes how it plays.") \
    X(T_HEAD_PICTURE, "GRAPHICS") \
    X(T_GAME, "Game") \
    X(T_GAME_H, "Widescreen, Offline Dundorma, your controller, cameras, hotkeys and more. Changes take effect the next time the game starts.") \
    X(T_HEAD_GAME, "GAME") \
    X(T_FOLDERS, "Folders and logs") \
    X(T_FOLDERS_H, "Where to find your memory cards, settings and photos, and the log from the last time you played.") \
    X(T_HEAD_FOLDERS, "FOLDERS AND LOGS") \
    X(T_QUIT, "Quit") \
    X(T_QUIT_H, "Closes the launcher without starting the game.") \
    X(T_BACK, "Back") \
    X(T_BACK_H, "Back to the page before.") \
    X(T_DEFAULTS, "Defaults") \
    X(T_DEFAULTS_H, "Puts every setting on this page back to its default.") \
    X(T_SKIP, "Skip this screen next time") \
    X(T_SKIP_H, "On: the game starts straight away next time. The launcher still opens if the game archive needs fixing, or if you start mh2 with --launcher (on Windows, hold Shift).") \
    X(T_CMDLINE, "(command line)") \
    X(T_FASTLOAD, "Fast loading") \
    X(T_FASTLOAD_H, "Cuts the wait on loading screens: going from the village to a hunt takes under 2 seconds instead of about 6. Movies, music and voices keep their normal speed, and your saves are not affected.") \
    X(T_PZKEYS, "Save state, pause and speed keys") \
    X(T_PZKEYS_H, "The keys for save states, pausing and fast-forwarding, and how fast fast-forward goes.") \
    X(T_HEAD_PZKEYS, "SAVE STATE, PAUSE AND SPEED KEYS") \
    X(T_PZ_PAUSE, "Pause key") \
    X(T_PZ_PAUSE_H, "Pauses the game and keeps the picture on the screen. Press it again to go on. The free camera has a pause key of its own. Change it in mh2.ini, or set it to none for no key.") \
    X(T_PZ_STEP, "Frame advance key") \
    X(T_PZ_STEP_H, "Moves a paused game forward one frame at a time. Hold it to keep going. Change it in mh2.ini, or set it to none for no key.") \
    X(T_PZ_FAST, "Fast-forward key") \
    X(T_PZ_FAST_H, "Hold it to speed the game up, with the sound off. It doesn't work in a pause, during movies or while you type. Change it in mh2.ini, or set it to none for no key.") \
    X(T_PZ_CAP, "Fast-forward speed") \
    X(T_PZ_CAP_H, "How much faster than normal fast-forward may go: 2, 3, 4, 6 or 8 times, or none for as fast as your PC can. Change it in mh2.ini, for example fast_forward_cap = 8.") \
    X(T_FREECAM, "Cameras") \
    X(T_FREECAM_H, "Fly a camera of your own through the village or a hunt and take photos, or turn the game's camera with the right stick.") \
    X(T_HEAD_FCKEYS, "CAMERAS") \
    X(T_FCK_TOGGLE, "Freecam key") \
    X(T_FCK_TOGGLE_H, "Turns the free camera on and off. W A S D, Q and E fly, the mouse looks around and its wheel sets the speed, Space pauses, P takes a photo, and Esc leaves. Change it in mh2.ini, or set it to none for no key.") \
    X(T_FCK_FWD, "Move forward") \
    X(T_FCK_BACK, "Move back") \
    X(T_FCK_LEFT, "Move left") \
    X(T_FCK_RIGHT, "Move right") \
    X(T_FCK_DOWN, "Move down") \
    X(T_FCK_UP, "Move up") \
    X(T_FCK_RESET, "Back to the game's camera") \
    X(T_FCK_NARROW, "Narrower view") \
    X(T_FCK_WIDE, "Wider view") \
    X(T_FCK_HOLD, "Hold") \
    X(T_FCK_PAUSE, "Pause key") \
    X(T_FCK_PAUSE_H, "Freezes the world while the free camera keeps flying. Press it again to go on. In a menu, a movie or a save, it waits until that is over. Change it in mh2.ini, or set it to none for no key.") \
    X(T_FCK_PHOTO, "Photo key") \
    X(T_FCK_PHOTO_H, "Takes a photo of the game while the free camera is on, and saves it in the photos folder. Change it in mh2.ini, or set it to none for no key.") \
    X(T_FCK_HIDE, "Hide the HUD key") \
    X(T_FCK_HIDE_H, "Does nothing yet. The key is kept free for hiding the HUD later.") \
    X(T_PICS, "Photos folder") \
    X(T_PICS_H, "Where your photos are saved. Normally the pictures folder in the user data folder.") \
    X(T_FCK_STEP, "Frame advance key") \
    X(T_FCK_STEP_H, "Moves the world forward one frame at a time while the free camera has it paused. Change it in mh2.ini, or set it to none for no key.") \
    X(T_FCK_H, "The key that does this while the free camera is on. Change it in mh2.ini, or set it to none for no key.") \
    X(T_FCOTHER, "Movement keys") \
    X(T_FCOTHER_H, "W A S D fly, Q and E go down and up, Shift is faster, Ctrl slower, Z and X zoom. R goes back to the game's view, Tab gives the controller back to the game, Esc leaves. Change the keys in mh2.ini, for example freecam_key_forward = I.") \
    /* the content page */ \
    X(T_CONTENT, "Content") \
    X(T_CONTENT_H, "Texture packs, which change how the game looks, and a translation pack, which replaces its text.") \
    X(T_HEAD_CONTENT, "CONTENT") \
    X(T_CONTENT_SUM_OFF, "texture packs off") \
    X(T_CONTENT_SUM_NONE, "no texture packs") \
    X(T_CONTENT_SUM, "%d of %d texture packs on") \
    X(T_PACKS_NONE, "No texture packs") \
    X(T_PACKS_NONE_H, "You have no texture packs yet. A pack is a folder of PNG files: open the packs folder, below, and put it in there.") \
    X(T_PACK_FILE1, "1 file") \
    X(T_PACK_FILES, "%s files") \
    X(T_PACK_NOFILES, "no files") \
    X(T_PACK_BY, "by %s") \
    X(T_PACK_MISSING, "folder missing") \
    X(T_PACK_NOKEY, "rename the folder") \
    X(T_PACK_H, "Left and Right turn this pack on or off. Choose it to move it up or down the list: when two packs change the same texture, the one higher up wins.") \
    X(T_PACK_MISSING_H, "This pack's folder is gone. Its place in the list is kept in case the folder comes back. Choose it if you want to forget it.") \
    X(T_PACK_NOKEY_H, "This pack is always on, because its folder's name can't be written in mh2.ini (it has an =, # or ; in it, starts with a [, or has a space at either end). Rename the folder, and you can turn it off.") \
    X(T_PACK_MORE, "%d more packs, not shown") \
    X(T_PACK_MORE_H, "This page shows the first 40 packs. The others stay as they are in mh2.ini.") \
    X(T_PACK_ON, "Turn on") \
    X(T_PACK_OFF, "Turn off") \
    X(T_PACK_UP, "Move up") \
    X(T_PACK_DOWN, "Move down") \
    X(T_PACK_FORGET, "Forget it") \
    X(T_CONTENT_PACKS, "Content packs") \
    X(T_CONTENT_NONE, "none installed") \
    X(T_CONTENT_PACKS_H, "Packs that add new content to the game. None are available yet.") \
    X(T_OPEN_PACKS, "Open the packs folder") \
    X(T_OPEN_PACKS_H, "Opens the folder where your texture packs go.") \
    X(T_PACKS_NOFOLDER, "(no folder)") \
    X(T_TP_OFF, "Off") \
    X(T_TP_NONE, "none installed") \
    X(T_TP_NONE_H, "OpenMH2 comes with no translation. A translation pack is a folder in the text_packs folder of the user data folder (Open the translation packs folder, below). To make one, see \"Making a translation pack\" in the guide.") \
    X(T_TP_H, "Left and Right choose a translation pack from the text_packs folder, or Off for the game's own text. It is used when you press Play. A save state made with a pack loads only with that pack.") \
    X(T_TP_CHECK, "This pack") \
    X(T_TP_OKV, "the game accepts it") \
    X(T_TP_BADV, "the game refuses it") \
    X(T_TP_OK_H, "The game looked at this pack's pack.ini, character map, text table and files, as it does when it starts, and found nothing to refuse.") \
    X(T_TP_BAD_H, "%s Choose another pack, or Off.") \
    X(T_TP_SKIP, "Folders not listed") \
    X(T_TP_SKIPV, "%d: rename them") \
    X(T_TP_SKIP_H, "These folders in text_packs have names that mh2.ini can't hold (a # or ; in the name, or spaces at either end). Rename them to choose them.") \
    X(T_OPEN_TPACKS, "Open the translation packs folder") \
    X(T_OPEN_TPACKS_H, "Opens the text_packs folder of the user data folder, where translation packs go, in your file manager. It is created if it does not exist.") \
    X(T_CONTENT_SUM_TP, "translation on") \
    X(T_CONTENT_SUM_TPBAD, "translation refused") \
    X(T_PLAY_TPBAD, "%s Choose another pack, or Off, on the Content page.") \
    X(T_FCIN, "Game input in the freecam") \
    X(T_FCIN_H, "neutral: your keyboard, mouse and gamepad fly the camera, and the game gets no button presses. pad: your gamepad keeps playing the game, and the keyboard and mouse fly the camera.") \
    X(T_FCSPEED, "Freecam speed") \
    X(T_FCSPEED_H, "How fast the free camera flies (normally 400). The mouse wheel changes it as you fly. To start with another speed, set it in mh2.ini, for example freecam_speed = 1500.") \
    X(T_FCPAD, "Gamepad: both sticks") \
    X(T_FCPAD_H, "On: press both sticks in together (L3 and R3) to turn the free camera on and off. The game then feels a press of just one stick a tiny moment late (60 ms). Off: the sticks work as in the game.") \
    X(T_CAMSTICK, "Camera on the right stick") \
    X(T_CAMSTICK_H, "Turns the game's camera with the right stick. The game attacks with that stick too, so hold turns the camera only while you hold L3, and on always does. The button and the stick can be changed in mh2.ini.") \
    X(T_CAMSMOOTH, "Modern camera") \
    X(T_CAMSMOOTH_H, "Lets the stick turn the camera freely in any direction, not in the D-pad's steps. It works when Camera on the right stick is at hold or on. A save state made with it needs it on.") \
    X(T_FCTL, "Frontier controls") \
    X(T_FCTL_CAM, "on (Frontier controls)") \
    X(T_FCTL_H, "Attacks on the face buttons and the camera on the right stick. The village and the menus keep the game's buttons. Turns on the Modern camera.") \
    X(T_MSTICK, "Left stick in menus") \
    X(T_MSTICK_H, "Lets you move through the game's menus with the left stick too. On the PS2, only the D-pad does that.") \
    X(T_GAMEPAD, "Gamepad") \
    X(T_GAMEPAD_H, "The gamepad you play with. First found is the first one your PC sees, even if you plug it in later.") \
    X(T_CONTROLLER, "Controller") \
    X(T_CONTROLLER_H, "Choose your gamepad, see what its buttons do, and let the left stick move through the menus.") \
    X(T_HEAD_CONTROLLER, "CONTROLLER") \
    X(T_GP_FIRST, "First found") \
    X(T_GP_NONE, "none found") \
    X(T_GP_NONE_H, "No gamepad was found. You can plug one in at any time (Xbox, PlayStation or Switch style). The keyboard plays too: the arrow keys are the D-pad.") \
    X(T_GP_ABSENT, "%s (not connected)") \
    X(T_PG_MENUS, "Menus") \
    X(T_PG_MENUS_H, "What moves you through the game's menus.") \
    X(T_GP_DPAD, "D-pad") \
    X(T_GP_DPAD_STICK, "D-pad or left stick") \
    X(T_PG_CONFIRM, "Confirm") \
    X(T_PG_CONFIRM_H, "In this Japanese game, Circle means yes.") \
    X(T_PG_BACK_H, "Cross means no, and goes back.") \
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
    X(T_PG_CAMERA_H, "To put the camera on the right stick, open Cameras on the Game page, then Camera settings.") \
    X(T_GP_CAM_RS, "right stick") \
    X(T_GP_CAM_HOLD, "D-pad, right stick on hold") \
    X(T_PG_BUTTONS, "Buttons") \
    X(T_CAMPAGE, "Camera settings") \
    X(T_CAMPAGE_H, "Puts the game's camera on the right stick, and sets how it turns.") \
    X(T_HEAD_CAMSTICK, "CAMERA SETTINGS") \
    X(T_CAMSTICK_BTN, "Camera stick button") \
    X(T_CAMSTICK_BTN_H, "The button to hold for the camera, when Camera on the right stick is set to hold: l3, select, l2 or r2. The game doesn't see that button. L3 is one it doesn't use while you play. Change it in mh2.ini.") \
    X(T_CAMSTICK_WHICH, "Camera stick") \
    X(T_CAMSTICK_WHICH_H, "The stick that moves the camera: right (the default) or left. Change it in mh2.ini.") \
    X(T_CAMSTICK_INV, "Camera stick, invert") \
    X(T_CAMSTICK_INV_H, "Flips the camera's direction: x is left and right, y is up and down, and xy is both. The game's own option (Options, Camera operation) flips the D-pad too, so leave that one at NORMAL and use this.") \
    X(T_CAMSTICK_SPEED, "Camera stick, speed") \
    X(T_CAMSTICK_SPEED_H, "How fast the camera turns when you push the stick all the way. 100 is as fast as the D-pad turns it. A lighter push turns it more slowly.") \
    X(T_JKEYS, "Japanese keyboard keys") \
    X(T_JKEYS_H, "Your stand-ins for the extra keys on a Japanese keyboard. Change them in mh2.ini, for example usb_key_yen = F1.") \
    X(T_HEAD_JKEYS, "JAPANESE KEYBOARD KEYS") \
    X(T_OPEN_DATA, "Open the user data folder") \
    X(T_OPEN_DATA_H, "Opens the folder with your memory cards, settings and log.") \
    X(T_OPEN_LOGS, "Open the logs folder") \
    X(T_OPEN_LOGS_V, "(the log and crash dumps)") \
    X(T_OPEN_LOGS_H, "If the game ever stops by itself, the files that say why are in here. Nothing is sent anywhere.") \
    X(T_SHOW_LOG, "Show the last log") \
    X(T_SHOW_LOG_H, "The end of the log from the last time you played.") \
    X(T_LOG_LINES, "mh2.log, %d lines") \
    X(T_NO_LOG, "(no log yet)") \
    X(T_SETTINGS_FILE, "Settings file") \
    X(T_SETTINGS_FILE_H, "Your settings are saved in this file. Lines you wrote yourself are kept.") \
    X(T_NONE_SET, "(none)") \
    X(T_HEAD_LOG, "THE LAST LOG") \
    X(T_LOG_KEYS, "Up, Down, PageUp and PageDown scroll. Cancel goes back.") \
    X(T_PAD_HINT, "Right button: choose. Bottom button: back.") \
    X(T_SAVE_Q, "Save the changes?") \
    X(T_YES, "Yes") \
    X(T_NO, "No") \
    X(T_OK, "OK") \
    X(T_SAVE_FAIL, "mh2.ini could not be saved") \
    X(T_PLAY_ANYWAY, "Play anyway") \
    X(T_OPEN_FAIL, "The folder could not be opened.") \
    X(T_SUM_DEFAULTS, "defaults") \
    X(T_SUM_SSAA, "anti-aliasing %s") \
    X(T_SUM_HIRES, "high resolution") \
    X(T_SUM_FULLSCREEN, "fullscreen") \
    X(T_SUM_SHARP, "sharp scaling") \
    X(T_SUM_WHOLE, "whole-number scaling") \
    X(T_SUM_WIDE_ON, "widescreen on") \
    X(T_SUM_WIDE_OFF, "widescreen off") \
    X(T_SUM_KEYBOARD, "keyboard typing on") \
    X(T_SUM_SEE, "see the page") \
    X(T_SUM_OFFLINE_HUB, "Offline Dundorma") \
    /* the game archive */ \
    X(T_DISC, "Game archive") \
    X(T_DISC_H, "Your game disc, packed into one file. It is made from your own copy of the Japanese game (disc SLPM-66280), and nothing is sent anywhere.") \
    X(T_HEAD_DISC, "GAME ARCHIVE") \
    X(T_CARDS_PAGE_H, "Choose the memory card for each slot, make a new one, or bring in cards from an earlier version.") \
    X(T_FREE, "Free space") \
    X(T_FREE_H, "The game archive needs about 2.7 GB of free space in the place shown above.") \
    X(T_ARC, "Status") \
    X(T_ARC_READY, "ready") \
    X(T_ARC_MISSING, "missing") \
    X(T_ARC_BAD, "not valid for this version") \
    X(T_ARC_NOTABLE, "the movie table is missing") \
    X(T_ARC_SUM_READY, "ready (%d files)") \
    X(T_ARC_FILE, "File") \
    X(T_ARC_SIZE, "Size (checked)") \
    X(T_ARC_SIZE_V, "%s, %d files") \
    X(T_ARC_SIZE_H, "The archive is the size it should be. Each file was checked against the NTSC-J disc when the archive was made.") \
    X(T_ARC_MISSING_H, "OpenMH2 needs the game archive to start the game. Make it from your own copy of the game: a disc image, or a folder with the disc's files.") \
    X(T_ARC_BAD_H, "This file isn't a game archive this version of OpenMH2 can use. Make it again from your own copy of the game.") \
    X(T_ARC_NOTABLE_H, "The movie table is missing. It is a small file next to the archive that keeps the movies in time. Making it takes about a minute.") \
    X(T_MAKE_ISO, "Make the archive from a disc image...") \
    X(T_MAKE_ISO_AGAIN, "Make the archive again from a disc image...") \
    X(T_MAKE_DIR, "Make the archive from a folder...") \
    X(T_MAKE_DIR_AGAIN, "Make the archive again from a folder...") \
    X(T_MAKE_ISO_H, "Choose the disc image (.iso) of your copy of the game. The archive is saved in the place shown above.") \
    X(T_MAKE_DIR_H, "Choose the folder with the disc's files (the one with SYSTEM.CNF in it). The archive is saved in the place shown above.") \
    X(T_MAKE_TABLE, "Make the movie table") \
    X(T_MAKE_TABLE_H, "Times the game's movies from the archive. You do this once, and it takes about a minute.") \
    X(T_CHOOSE_ARC, "Choose another archive...") \
    X(T_CHOOSE_ARC_H, "Use a game archive you keep somewhere else. OpenMH2 remembers where it is.") \
    X(T_PLAY_NOARC, "The game can't start because the game archive is missing. Choose Game archive on the Home page.") \
    X(T_PLAY_NOARC_BAD, "The game can't start because the game archive is not valid for this version. Choose Game archive on the Home page.") \
    X(T_PLAY_NOARC_NOTABLE, "The game can't start because the movie table is missing. Choose Game archive on the Home page.") \
    X(T_BANNER, "The game archive is missing. Choose Game archive.") \
    X(T_BANNER_BAD, "The game archive is not valid for this version. Choose Game archive.") \
    X(T_BANNER_NOTABLE, "The movie table is missing. Choose Game archive.") \
    X(T_ARC_BADFILE, "That file is not a game archive for this version of OpenMH2.") \
    X(T_MAKING, "MAKING THE GAME ARCHIVE") \
    X(T_MK_READING, "Reading   %s") \
    X(T_MK_STAGE_SIZE, "Getting ready...") \
    X(T_MK_FILE_OF, "File %d of %d   %s") \
    X(T_MK_CHECKING, "Checking each file against the NTSC-J disc.") \
    X(T_MK_MOVIE_OF, "Timing the movies: %d of %d") \
    X(T_MK_MOVIES_NOTE, "The game's movies are timed once, from the archive.") \
    X(T_MK_STEP, "Step %d of 2") \
    X(T_MK_CANCEL, "Cancel") \
    X(T_MK_CANCEL_H, "Stops, and removes the half-written file.") \
    X(T_MK_DONE, "Your game archive is ready") \
    X(T_MK_DONE_V, "%s, %d files, checked") \
    X(T_MK_CONTINUE, "Continue") \
    X(T_MK_CONTINUE_H, "Goes on.") \
    X(T_MK_FAILED, "The game archive could not be made") \
    X(T_MK_BADSUM, "%s does not match the NTSC-J disc. It is from another version of the game, or your copy is damaged.") \
    X(T_MK_SHORT, "%s is shorter than the same file on the NTSC-J disc. The copy is damaged or incomplete.") \
    X(T_MK_MISSING, "%s is missing from %s. That folder does not contain the files of the NTSC-J disc.") \
    X(T_MK_NODISC, "%.*s contains no disc image (*.iso) and no disc files (SYSTEM.CNF).") \
    X(T_MK_NOTDISC, "%.*s is not a disc image or a folder.") \
    X(T_MK_SIZE, "%s is not the size it has on the NTSC-J disc. It is another version of the game, or the copy is damaged.") \
    X(T_MK_NOTISO, "%s can't be read as a disc image. It must be an ordinary .iso file of a PS2 disc (ISO 9660 with 2048-byte sectors).") \
    X(T_MK_NOTONDISC, "%s is not on that disc image, so this is not the NTSC-J disc.") \
    X(T_MK_LAYOUT, "%s is not in the place, or not the size, it has on the NTSC-J disc. This is another version of the game.") \
    X(T_MK_TAIL, "%s ends differently from the same file on the NTSC-J disc. It is another version of the game, or the copy is damaged.") \
    X(T_MK_READ, "%s could not be read (%s)") \
    X(T_MK_WRITE, "The game archive could not be written in %s (%s). If the disk is full, free some space.") \
    X(T_MK_OPEN, "%s could not be opened (%s)") \
    X(T_MK_OTHER, "The game archive could not be made: %s") \
    X(T_MK_NOTABLE, "The game archive is made, but its movie table is not: %s") \
    X(T_MK_SPACE, "Not enough free space. The game archive needs %s, but the folder %s has only %s free. Free some space, or choose another place with archive = FILE in mh2.ini.") \
    X(T_MK_NOSPACE_FOLDER, "There is no folder to put the game archive in.") \
    /* the memory cards */ \
    X(T_CARDS_PAGE, "Memory cards") \
    X(T_HEAD_CARDS, "MEMORY CARDS") \
    X(T_PORT1, "Slot 1") \
    X(T_PORT2, "Slot 2") \
    X(T_PORT1_H, "The memory card in slot 1. Left and Right choose from the cards in your memory cards folder.") \
    X(T_PORT2_H, "The memory card in slot 2 (normally none). Left and Right choose from the cards in your memory cards folder.") \
    X(T_CARD_NONE, "none") \
    X(T_CARD_NEW, "%s (new)") \
    X(T_CARD_INFO, "%s, %s") \
    X(T_CARD_INUSE, "in use") \
    X(T_CARD_ROW_H, "One of the cards in your memory cards folder. To play with it, choose it in a slot above.") \
    X(T_CARD_MORE, "(%d more in the folder)") \
    X(T_NEWCARD, "New card...") \
    X(T_NEWCARD_H, "Sets up a new, empty memory card for a slot. The file is made when the game first starts with it.") \
    X(T_IMPORT, "Import cards from an earlier version...") \
    X(T_IMPORT_H, "Copies your memory cards from an earlier version of OpenMH2. The old files stay as they are, and no card is ever overwritten.") \
    X(T_IMPORT_NONE, "(none found)") \
    X(T_IMPORT_NONE_H, "No cards from an earlier version were found. OpenMH2 looked for the memcards folder in the user data folder, and for memcard1 and memcard2 in mh2.ini.") \
    X(T_IMPORT_DONE, "Copied %d card(s) into the memory cards folder. %d were already there and were left alone.") \
    X(T_IMPORT_FAIL, "A card could not be copied. See the log.") \
    X(T_OPEN_CARDS, "Open the memory cards folder") \
    X(T_OPEN_CARDS_H, "Opens the folder with your memory cards.") \
    X(T_NO_CARDS_DIR, "(no folder)") \
    X(T_HEAD_NEWCARD, "NEW MEMORY CARD") \
    X(T_NC_NAME, "Name") \
    X(T_NC_NAME_H, "Type a file name for the card, then press Enter. You can leave out .ps2.") \
    X(T_NC_PORT, "For slot") \
    X(T_NC_PORT_H, "The slot the new card goes in.") \
    X(T_NC_MAKE, "Make the card") \
    X(T_NC_MAKE_H, "Puts the new card in the slot. The empty card itself is made when the game starts.") \
    X(T_NC_BAD, "%s can't be used as a card name. Use a plain file name, with no folder and not ending in .journal, .tmp, .bak or .lock.") \
    X(T_NC_EXISTS, "%s is already in the memory cards folder. Choose it in the slot rows instead.") \
    X(T_NC_FIXED, "Slot %d is set on the command line.") \
    /* the game, built from the player's game archive with the kit */ \
    X(T_BUILD, "BUILDING THE GAME") \
    X(T_BD_INTRO, "OpenMH2 builds the game on your PC from your game archive, with the tools in the kit folder. It does this once, and again after an update. You don't need your disc.") \
    X(T_BD_STEP, "Step %d of %d: %s") \
    X(T_BD_START, "Starting") \
    X(T_BD_NOTE, "Takes 5 to 15 minutes. You can do other things, but keep this window open.") \
    X(T_BD_CANCEL, "Cancel") \
    X(T_BD_CANCEL_H, "Stops, and removes what was made so far. You can build the game later from the Home page.") \
    X(T_BD_STOPPING, "Stopping...") \
    X(T_BD_DONE, "The game is built") \
    X(T_BD_DONE_V, "It is saved in the user data folder, and the temporary files are gone") \
    X(T_BD_FAILED, "The game could not be built") \
    X(T_BD_AGAIN, "Try again") \
    X(T_BD_LOGS, "Open the logs folder") \
    X(T_BD_LATER, "Later") \
    X(T_GAMEPROG, "Build the game") \
    X(T_GAMEPROG_H, "Builds the game on your PC from your game archive, with the tools in the kit folder. This happens once, and again after an update. You don't need your disc.") \
    X(T_GP_READY, "built") \
    X(T_GP_NOT, "not built yet") \
    X(T_PLAY_NOCORE, "The game is not built yet. Choose \"Build the game\" first.") \
    /* the first start */ \
    X(T_HEAD_FIRST, "FIRST-TIME SETUP") \
    X(T_FIRST_STEP, "Step %d of %d: %s") \
    X(T_FIRST_BUILD, "Building the game") \
    X(T_FIRST_1, "Your game files") \
    X(T_FIRST_2, "Making the game archive") \
    X(T_FIRST_3, "Your save") \
    X(T_FIRST_1_H, "OpenMH2 needs your own copy of Monster Hunter 2 (Dos), the Japanese PS2 game (disc SLPM-66280). Choose its disc image (.iso), or a folder with its files.") \
    X(T_FIRST_USE, "Use the %s") \
    X(T_FIRST_USE_ISO, "disc image") \
    X(T_FIRST_USE_DIR, "folder") \
    X(T_FIRST_USE_H, "Found on your PC. Choose it to make the game archive from it.") \
    X(T_FIRST_LATER, "Set up later") \
    X(T_FIRST_LATER_H, "Goes to the Home page. This setup comes back the next time you start, until the game is set up.") \
    X(T_FIRST_3_H, "Your progress is saved on a memory card, which is a file on your PC. Start a new card, or bring your cards from an earlier version.") \
    X(T_FIRST_NEWCARD, "Start a new memory card") \
    X(T_FIRST_NEWCARD_H, "The game makes an empty card, Mcd001.ps2, in the memory cards folder the first time it starts.") \
    X(T_FIRST_IMPORT, "Import cards from an earlier version") \
    X(T_FIRST_FINISH, "Go to the Home page") \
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
    X(T_FPS_H, "How many pictures you see each second. 30 is the original. 60, 120 and 144 look smoother, and the game plays the same. With fewer than 8 processor threads, 120 and 144 run at 60. If your PC falls behind, the rate goes down by itself.") \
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
