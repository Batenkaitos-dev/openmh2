# mh2, the 64-bit host: the window and the presentation,
# the input, the sound device (SDL3), and the GS renderer mh2gs (paraLLEl-GS on Vulkan, built from
# pc/gs/ into its own shared library, LGPL-3.0-or-later, which mh2 loads at run time).
# tools/pc/build.py --target host builds it into build/pc/<platform>-x86_64: mh2 and mh2gs side by side.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "mh2 is 64-bit (3.1): use pc/host/cmake/linux-x86_64.cmake or mingw-x86_64.cmake")
endif()
if(NOT MH2_PLATFORM)
  set(MH2_PLATFORM linux)
endif()
set(_unused "${Python3_EXECUTABLE}")   # build.py passes it for the core
# The tests' executables, as the core's mh2_add_exe_test runs them (pc/core/CMakeLists.txt): under
# MH2_TEST_COPY (winrun: the build tree is on WSL's share) a copy in the temp directory, since one
# run in place there stays locked and its next link fails (Permission denied).
option(MH2_TEST_COPY "run the tests' executables from a copy in the temp directory" OFF)
function(host_add_exe_test name exe)
  if(MH2_TEST_COPY)
    add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}" "-DEXE=$<TARGET_FILE:${exe}>" "-DARGS=${ARGN}"
             -P "${MH2_ROOT}/pc/tests/run_copy.cmake")
  else()
    add_test(NAME ${name} COMMAND ${exe} ${ARGN})
  endif()
endfunction()
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(SDL3 REQUIRED CONFIG)

# The disc archive maker's built-in tables (arcmake.c), from config/disc_layout.txt and config/disc.sha1.
include("${CMAKE_CURRENT_LIST_DIR}/cmake/arc_tables.cmake")
mh2_arc_tables("${CMAKE_CURRENT_BINARY_DIR}/arc_tables.inc" "${MH2_ROOT}")

# The check of a chosen text pack (textpack.c) loads the pack's text table with the core's own code (host_text.c, which needs the
# SHA-256 of host_sha256.c): the launcher and the core refuse a table on the same line. Those two files are the core's, compiled
# here for a 64-bit host (their HOST marker names cdecl, which this target has by default).
set(MH2_TEXTPACK_SRCS textpack.c "${MH2_ROOT}/pc/core/io/host_text.c" "${MH2_ROOT}/pc/core/io/host_sha256.c")
set_source_files_properties("${MH2_ROOT}/pc/core/io/host_text.c" "${MH2_ROOT}/pc/core/io/host_sha256.c"
                            PROPERTIES COMPILE_OPTIONS "-I${MH2_ROOT}/pc/core;-Wno-ignored-attributes")
add_executable(mh2 main.c ${MH2_TEXTPACK_SRCS} hostfs.c core_args.c core_kind.c process.c gs.c present.c scale.c hfr.c input.c camstick.c keyboard.c states.c freecam.c pace.c packs.c audio.c movie.c settings.c launcher.c gpu.c launcher_make.c launcher_build.c arcmake.c sha1.c movietable.c movielib.c launcher_ui.c launcher_stb.c launcher_font.c launcher_text.c play.c cards.c crash.c
                   "${MH2_ROOT}/pc/ipc/mh2ipc_os_${MH2_PLATFORM}.c")
  # the release host: without the development-only features
target_include_directories(mh2 PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_BINARY_DIR}" "${MH2_ROOT}/pc")
# gpu.c asks Vulkan for the graphics cards' names: the headers alone, the loader is opened when it is asked (a host without them lists none).
set_source_files_properties(gpu.c PROPERTIES INCLUDE_DIRECTORIES "${MH2_ROOT}/tools/deps/src/parallel-gs/Granite/third_party/khronos/vulkan-headers/include")
# stb_truetype's code is the library's (public domain, unmodified): compiled apart from the host's own warnings. The font is
# embedded with C23's #embed.
set_source_files_properties(launcher_stb.c PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties(launcher_font.c PROPERTIES COMPILE_OPTIONS "-std=c23")
set_property(SOURCE launcher_font.c APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/fonts/NotoSans-Regular.ttf")
target_compile_options(mh2 PRIVATE -Wall -Wextra -Werror)
# The guard (hostfs.h): every file of mh2 is compiled with hostfs.h first, which makes the C library's ANSI names (fopen, remove,
# rename, getenv) an error; a file opens through hfs_fopen and the others. Only hostfs.c, which implements them, is let alone.
target_compile_options(mh2 PRIVATE -include "${CMAKE_CURRENT_LIST_DIR}/hostfs.h")
set_source_files_properties(hostfs.c PROPERTIES COMPILE_DEFINITIONS MH2_HOSTFS_IMPL)
target_link_libraries(mh2 PRIVATE SDL3::SDL3)
if(MH2_PLATFORM STREQUAL "linux")
  target_link_libraries(mh2 PRIVATE m)   # pow, lrintf (movie.c)
endif()
set_target_properties(mh2 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
if(MH2_PLATFORM STREQUAL "windows")
  # SDL3.dll beside the executable
  add_custom_command(TARGET mh2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:mh2>)
endif()
  if(MH2_PLATFORM STREQUAL "linux")
    # The release folder carries its own SDL3: the executable finds libSDL3.so.0 beside itself, never in the build tree.
    set_target_properties(mh2 PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN")
    add_custom_command(TARGET mh2 POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:mh2>/$<TARGET_SONAME_FILE_NAME:SDL3::SDL3>)
  endif()

# The movies: mh2movie (pc/movie, FFmpeg's LGPL shared libraries), which mh2 loads at run
# time; tools/pc/movie_table.py drives the same library at setup to measure the movies' timing.
# On Windows, FFmpeg is where winrun found the Windows toolchain (the checkout's
# tools/deps/windows-x64, then origin's), beside its llvm-mingw.
if(MH2_PLATFORM STREQUAL "windows")
  set(_ffdefault "${MH2_ROOT}/tools/deps/windows-x64/ffmpeg")
  set(_ffmingw "${MH2_LLVM_MINGW}")
  if(NOT _ffmingw AND DEFINED ENV{MH2_LLVM_MINGW})
    file(TO_CMAKE_PATH "$ENV{MH2_LLVM_MINGW}" _ffmingw)
  endif()
  if(NOT EXISTS "${_ffdefault}/include/libavformat/avformat.h" AND _ffmingw)
    get_filename_component(_ffdefault "${_ffmingw}/../ffmpeg" ABSOLUTE)
  endif()
else()
  set(_ffdefault "${MH2_ROOT}/tools/deps/linux-x64/ffmpeg")
endif()
set(FFMPEG_DIR "${_ffdefault}" CACHE PATH "FFmpeg with headers and shared libraries (tools/setup)")
if(NOT EXISTS "${FFMPEG_DIR}/include/libavformat/avformat.h" AND EXISTS "${_ffdefault}/include/libavformat/avformat.h")
  # a build directory configured before the lookup keeps an unusable path in its cache
  set(FFMPEG_DIR "${_ffdefault}" CACHE PATH "FFmpeg with headers and shared libraries (tools/setup)" FORCE)
endif()
if(EXISTS "${FFMPEG_DIR}/include/libavformat/avformat.h")
  add_subdirectory("${MH2_ROOT}/pc/movie" movie-ffmpeg)
  add_dependencies(mh2 mh2movie)
else()
  message(WARNING "FFmpeg not found in ${FFMPEG_DIR}: mh2 without movies (run tools/setup)")
endif()

# The renderer: paraLLEl-GS (tools/setup fetches it at the pinned commit, with the port's patch).
set(PARALLEL_GS_DIR "${MH2_ROOT}/tools/deps/src/parallel-gs" CACHE PATH "paraLLEl-GS checkout with its submodules")
option(MH2_HOST_GS "Build the paraLLEl-GS renderer (mh2gs)" ON)
if(MH2_HOST_GS)
  if(NOT EXISTS "${PARALLEL_GS_DIR}/gs/gs_interface.hpp")
    message(FATAL_ERROR "paraLLEl-GS not found in ${PARALLEL_GS_DIR}: run tools/setup, "
                        "or configure with -DMH2_HOST_GS=OFF for a host without graphics")
  endif()
  enable_language(CXX)
  add_subdirectory(mh2gs)
  add_dependencies(mh2 mh2gs mh2hw)
endif()

# The host's check (Linux): mh2 runs mh2-fake-core (the core's build, pc/core/ipc/tests) without a
# window or renderer; the core ends after exactly 120 VSyncs (--quit-after), with status 0. An empty
# settings file (no user's mh2.ini read) and an empty file for the launcher's disc archive (the fake
# core reads none).
# A build with a tag (build.py --tag T) is in <platform>-x86_64-T: its fake core is in <platform>-i686-T (the
# same suffix: a variant or the tag), not in the untagged build, which can be an older one whose
# IPC version the host refuses (the fake core aborts: 0xc0000409 on Windows).
get_filename_component(_hostdir "${CMAKE_BINARY_DIR}" NAME)
string(REGEX REPLACE "^${MH2_PLATFORM}-x86_64" "" _suffix "${_hostdir}")
set(_fake "${CMAKE_BINARY_DIR}/../${MH2_PLATFORM}-i686${_suffix}/core/mh2-fake-core")
# These runs are automated (the guard, main.c): they name their cards folders, here in
# the build tree (made only if a run makes marks or has a card: these don't).
set(_dirs --set "cards=${CMAKE_CURRENT_BINARY_DIR}/test-data/cards")
if(MH2_PLATFORM STREQUAL "linux")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini" "")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc" "")
  host_add_exe_test(host_fake_core mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc"
                    --no-window --gs-off --mute --no-card --quit-after 120 --core "${_fake}" ${_dirs})
  # mh2.ini's problems, each reported with its line (tests/settings_test.ini), and the run goes on
  host_add_exe_test(host_settings mh2 --config "${CMAKE_CURRENT_LIST_DIR}/tests/settings_test.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc"
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_settings PROPERTIES PASS_REGULAR_EXPRESSION
    "line 4: no button .bogus.*line 5: .nonsense. is not a gamepad button name.*line 9: ssaa is 1 [(]off[)], 2, 4, 8 or 16: ignored.*line 11: expected key = value.*line 12: .orig. is a setting of an earlier version.*line [0-9]+: .Nonsense. is not a key name.*unknown setting .usb_key_bogus.*line [0-9]+: .Nonsensestate. is not a key name.*enhancements: ssaa 4, hires on.*textures: dump on, packs on, folder /tmp/mh2-settings-test-textures.*keyboard typing: connected [(]F9 switches between typing.*widescreen_hud: corners [(]the HUD.*widescreen: on [(]the camera and the 2D picture are 16:9.*save states: folder /tmp/mh2-settings-test-states[;] F5 saves, End loads, none and PageUp choose the slot.*mh2-core ended [(]0[)] after 2 VSyncs")
  # hires = 4 is read, hires = 3 is refused with the row's rule and its line, and the run goes on; the control reads no bad value
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-hires.ini" "hires = 4\nhires = 3\n")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-hires-ok.ini" "hires = 4\nhires = on\n")
  host_add_exe_test(host_hires_rule mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-hires.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc"
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_hires_rule PROPERTIES PASS_REGULAR_EXPRESSION "line 2: hires is off, on [(]2x[)], 2 or 4: ignored")
  host_add_exe_test(host_hires_rule_ctl mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-hires-ok.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc"
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_hires_rule_ctl PROPERTIES PASS_REGULAR_EXPRESSION "line 2: hires is off, on [(]2x[)], 2 or 4: ignored" WILL_FAIL TRUE)
  # renderer = new where the new renderer cannot be made (planted: no graphics card is needed): the standard one is loaded after all; the control has renderer = standard
  # "Hunt with friends" by the settings file, the way a player has it (the runs of tools/netlab give the words on the command line): no translation pack is set, and the name has a comma, which
  # parts the words of --net-play.
    # a settings file with the frame rate (fps = 144), the old key of a development build (fps60 = on) and a rate not offered (fps = 50):
    # fps is read (line 1 says nothing), fps60 is a setting it does not use, 50 is refused with the row's rule; the fake core runs
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-old-fps.ini" "fps = 144\nfps60 = on\nfps = 50\n")
    host_add_exe_test(host_old_fps mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-old-fps.ini"
                      --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc"
                      --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
    set_tests_properties(host_old_fps PROPERTIES PASS_REGULAR_EXPRESSION
      "line 2: .fps60. is a setting of an earlier version and is not used now.*line 3: fps is 30, 60, 120 or 144: ignored.*mh2-core ended [(]0[)]"
      FAIL_REGULAR_EXPRESSION "line 1:|in-between|unknown setting")
  # the enhancements' options: --ssaa N alone, --hires (implies ssaa 4), --ssaa 1 over hires = on; off says nothing
  host_add_exe_test(host_ssaa mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc" --ssaa 8
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_ssaa PROPERTIES PASS_REGULAR_EXPRESSION "enhancements: ssaa 8, hires off")
  host_add_exe_test(host_hires mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc" --hires --ssaa 2
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_hires PROPERTIES PASS_REGULAR_EXPRESSION "enhancements: ssaa 4, hires on")
  host_add_exe_test(host_hires4 mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc" --set hires=4 --ssaa 2
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_hires4 PROPERTIES PASS_REGULAR_EXPRESSION "enhancements: ssaa 16, hires 4x")
  # the textures' options: each alone, and what the usage names
  host_add_exe_test(host_texture_dump mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc" --texture-dump --textures /tmp/mh2-test-textures
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_texture_dump PROPERTIES PASS_REGULAR_EXPRESSION
    "textures: dump on, packs off, folder /tmp/mh2-test-textures.*mh2-core ended [(]0[)]")
  host_add_exe_test(host_texture_packs mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc" --texture-packs
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_texture_packs PROPERTIES PASS_REGULAR_EXPRESSION "textures: dump off, packs on")
  host_add_exe_test(host_help mh2 --help)
  # (a setting without a help text is printed by its name: no line ends after its key)
  set_tests_properties(host_help PROPERTIES PASS_REGULAR_EXPRESSION
    "--texture-dump.*--texture-packs.*--textures FOLDER.*--usb-keyboard"
    FAIL_REGULAR_EXPRESSION "[(]null[)]|  \r?\n")
  # widescreen: the setting reaches the core as --widescreen
  host_add_exe_test(host_widescreen mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc" --widescreen
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_widescreen PROPERTIES PASS_REGULAR_EXPRESSION "widescreen: on [(]the camera and the 2D picture are 16:9")
  # the modern camera's key in mh2.ini: camera_modern turns it on (with the camera stick on); the key's old name is unknown
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-camera-modern.ini" "camera_stick = hold\ncamera_modern = on\n")
  host_add_exe_test(host_camera_modern mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-camera-modern.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc"
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_camera_modern PROPERTIES PASS_REGULAR_EXPRESSION "modern camera: on"
                       FAIL_REGULAR_EXPRESSION "unknown setting")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-camera-old.ini" "camera_stick = hold\ncamera_smooth = on\n")
  host_add_exe_test(host_camera_oldkey mh2 --config "${CMAKE_CURRENT_BINARY_DIR}/test-camera-old.ini"
                    --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc"
                    --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_camera_oldkey PROPERTIES PASS_REGULAR_EXPRESSION "line 2: unknown setting .camera_smooth."
                       FAIL_REGULAR_EXPRESSION "modern camera: on")
  # an automated run never shows the launcher, whatever else it is told: on SDL's dummy video driver a launcher that
  # opened would wait for a key for ever (the test's timeout), and its window would be a line in the log
  add_test(NAME host_launcher_guard COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEODRIVER=dummy MH2_LAUNCHER_SOFTWARE=1
           "$<TARGET_FILE:mh2>" --launcher --config "${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini"
           --archive "${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc"
           --no-window --gs-off --mute --no-card --quit-after 2 --core "${_fake}" ${_dirs})
  set_tests_properties(host_launcher_guard PROPERTIES TIMEOUT 60 PASS_REGULAR_EXPRESSION "mh2-core ended [(]0[)] after 2 VSyncs")
  add_test(NAME host_ssaa_bad COMMAND "${CMAKE_COMMAND}" "-DEXE=$<TARGET_FILE:mh2>"
           "-DARGS=--config;${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini;--ssaa;3;--no-window;--gs-off;--quit-after;2;--core;${_fake};${_dirs}"
           "-DEXPECT=usage: mh2"
           -P "${CMAKE_CURRENT_LIST_DIR}/tests/expect_error.cmake")
  set_tests_properties(host_fake_core PROPERTIES PASS_REGULAR_EXPRESSION "mh2-core ended [(]0[)] after 120 VSyncs")
  # the core's fatal error in an unattended run (here --no-window and --quit-after): logged, mh2 exits
  # with an error code (the fake core's own status is 0), and no box waits for a click
  add_test(NAME host_fatal COMMAND "${CMAKE_COMMAND}" "-DEXE=$<TARGET_FILE:mh2>"
           "-DARGS=--config;${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini;--archive;${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc;--no-window;--gs-off;--mute;--no-card;--quit-after;120;--core;${_fake};${_dirs}"
           "-DEXPECT=mh2-core stopped: the fake core's fatal error"
           -P "${CMAKE_CURRENT_LIST_DIR}/tests/expect_error.cmake")
  set_tests_properties(host_fatal PROPERTIES ENVIRONMENT "MH2_FAKE_FATAL=30" TIMEOUT 90)
  # a card another copy of OpenMH2 holds (cards.c): its lock names a live process (1, init), so OpenMH2 refuses it
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-locked.ps2" "")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-locked.ps2.lock" "1\n")
  add_test(NAME host_card_lock COMMAND "${CMAKE_COMMAND}" "-DEXE=$<TARGET_FILE:mh2>"
           "-DARGS=--config;${CMAKE_CURRENT_BINARY_DIR}/test-empty.ini;--archive;${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc;--no-window;--gs-off;--mute;--no-card;--quit-after;2;--memcard1;${CMAKE_CURRENT_BINARY_DIR}/test-locked.ps2;--core;${_fake};${_dirs}"
           "-DEXPECT=is in use by another copy of OpenMH2 [(]process 1[)]"
           -P "${CMAKE_CURRENT_LIST_DIR}/tests/expect_error.cmake")
endif()


# The guard (main.c): every automated form of a run without folders of its own stops, and makes
# nothing in the user data folder (on Linux a fake one, which a run of the player's kind then uses).
if(MH2_PLATFORM STREQUAL "linux")
  add_test(NAME host_guard COMMAND "${CMAKE_COMMAND}" "-DEXE=$<TARGET_FILE:mh2>"
           "-DDISC=${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc" "-DDATA=${CMAKE_CURRENT_BINARY_DIR}/guard-data"
           -DFAKE_HOME=1 -DRELEASE=1 -P "${CMAKE_CURRENT_LIST_DIR}/tests/guard_test.cmake")
elseif(NOT MH2_TEST_COPY)   # Windows: the stops only; %APPDATA% can't be moved (guard_test.cmake)
  add_test(NAME host_guard COMMAND "${CMAKE_COMMAND}" "-DEXE=$<TARGET_FILE:mh2>"
           "-DDISC=${CMAKE_CURRENT_BINARY_DIR}/test-disc.arc" "-DDATA=${CMAKE_CURRENT_BINARY_DIR}/guard-data"
           -DRELEASE=1 -P "${CMAKE_CURRENT_LIST_DIR}/tests/guard_test.cmake")
endif()

# The frame rate in a release (1.1.0): --help names --fps (30, 60, 120 or 144) and none of the development builds' frame rate switches;
# a rate the release does not offer and --fps60 (a development build's option) are refused with the usage line before anything starts
# (the options after them, which nothing reads then, would only run the game without a window for 2 VSyncs; the timeout stops it).
  host_add_exe_test(host_release_help mh2 --help)
  set_tests_properties(host_release_help PROPERTIES PASS_REGULAR_EXPRESSION "usage: mh2 .options.*--ssaa.*--fps 30.60.120.144"
    FAIL_REGULAR_EXPRESSION "--fps60|MH2_PASS|MH2_HFR|in-between")
  host_add_exe_test(host_release_no_fps mh2 --fps 50 --no-window --gs-off --mute --quit-after 2)
  set_tests_properties(host_release_no_fps PROPERTIES PASS_REGULAR_EXPRESSION "usage: mh2" FAIL_REGULAR_EXPRESSION "mh2-core" TIMEOUT 20)
  host_add_exe_test(host_release_no_fps60 mh2 --fps60 --no-window --gs-off --mute --quit-after 2)
  set_tests_properties(host_release_no_fps60 PROPERTIES PASS_REGULAR_EXPRESSION "usage: mh2" FAIL_REGULAR_EXPRESSION "mh2-core" TIMEOUT 20)

# The PC keyboard as the game's USB keyboard (keyboard.c): the mapping, the typing toggle, the bindings, the ring.
# The timing of 120 and 144 frames per second (hfr.c): the alphas of a game frame, the clock, the divider, the step down.
add_executable(host_hfr_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_hfr_test PRIVATE m)
host_add_exe_test(host_hfr host_hfr_test)
# its control: the ring asked of 30 must fail
host_add_exe_test(host_hfr_control host_hfr_test control)
set_tests_properties(host_hfr_control PROPERTIES WILL_FAIL TRUE)
# the presenter's beat's control: a plan that does not follow it stands a refresh beside it at every second refresh, and must fail
host_add_exe_test(host_hfr_beat_control host_hfr_test beat)
set_tests_properties(host_hfr_beat_control PROPERTIES WILL_FAIL TRUE)
# the presenter's repaints: drawn at once, as before, a window that is asked all the time must show too few frames
host_add_exe_test(host_hfr_repaint_control host_hfr_test repaint)
set_tests_properties(host_hfr_repaint_control PROPERTIES WILL_FAIL TRUE)
# the presenter's choice's control: the same test built against the rule before (a picture older than the one shown is shown) must fail
add_executable(host_hfr_pick_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_pick_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_pick_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_pick_old_test PRIVATE HFR_PICK_OLD)
target_link_libraries(host_hfr_pick_old_test PRIVATE m)
host_add_exe_test(host_hfr_pick_control host_hfr_pick_old_test)
set_tests_properties(host_hfr_pick_control PROPERTIES WILL_FAIL TRUE)
# the step back up's control: the same test built against the rule before (a step down is for the rest of the run) must fail
add_executable(host_hfr_back_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_back_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_back_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_back_old_test PRIVATE HFR_BACK_OLD)
target_link_libraries(host_hfr_back_old_test PRIVATE m)
host_add_exe_test(host_hfr_back_control host_hfr_back_old_test)
set_tests_properties(host_hfr_back_control PROPERTIES WILL_FAIL TRUE)
# the control of the step down part of the way: hfr_test.c built against the rule before (144, 120, 60, 30) must fail
add_executable(host_hfr_down_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_down_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_down_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_down_old_test PRIVATE HFR_DOWN_OLD)
target_link_libraries(host_hfr_down_old_test PRIVATE m)
host_add_exe_test(host_hfr_down_control host_hfr_down_old_test)
set_tests_properties(host_hfr_down_control PROPERTIES WILL_FAIL TRUE)
# the control of the way back from 30: hfr_test.c built against the rule before (no return from 30)
add_executable(host_hfr_back30_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_back30_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_back30_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_back30_old_test PRIVATE HFR_BACK30_OLD)
target_link_libraries(host_hfr_back30_old_test PRIVATE m)
host_add_exe_test(host_hfr_back30_control host_hfr_back30_old_test)
set_tests_properties(host_hfr_back30_control PROPERTIES WILL_FAIL TRUE)
# the control of the window on a slow card: hfr_test.c built against the rule before (a late copy given up at 50 ms, none waited for)
add_executable(host_hfr_late_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_late_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_late_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_late_old_test PRIVATE HFR_LATE_OLD)
target_link_libraries(host_hfr_late_old_test PRIVATE m)
host_add_exe_test(host_hfr_late_control host_hfr_late_old_test)
set_tests_properties(host_hfr_late_control PROPERTIES WILL_FAIL TRUE)

# the control of a slow card's step down: hfr_test.c built against the rule before (late pictures count at real time alone)
add_executable(host_hfr_slow_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_slow_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_slow_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_slow_old_test PRIVATE HFR_SLOW_OLD)
target_link_libraries(host_hfr_slow_old_test PRIVATE m)
host_add_exe_test(host_hfr_slow_control host_hfr_slow_old_test)
set_tests_properties(host_hfr_slow_control PROPERTIES WILL_FAIL TRUE)

# the control of the steps that begin behind: hfr_test.c built against the rule before (every step drawn whole)
add_executable(host_hfr_behind_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_behind_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_behind_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_behind_old_test PRIVATE HFR_BEHIND_OLD)
target_link_libraries(host_hfr_behind_old_test PRIVATE m)
host_add_exe_test(host_hfr_behind_control host_hfr_behind_old_test)
set_tests_properties(host_hfr_behind_control PROPERTIES WILL_FAIL TRUE)

# the control of the steps down that are due: hfr_test.c built to forget only the one that was done (one cause was two steps down)
add_executable(host_hfr_due_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_due_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_due_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_due_old_test PRIVATE HFR_DUE_OLD)
target_link_libraries(host_hfr_due_old_test PRIVATE m)
host_add_exe_test(host_hfr_due_control host_hfr_due_old_test)
set_tests_properties(host_hfr_due_control PROPERTIES WILL_FAIL TRUE)

# the control of a dead card: hfr_test.c built to wait for one at every step
add_executable(host_hfr_stuck_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_stuck_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_stuck_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_stuck_old_test PRIVATE HFR_STUCK_OLD)
target_link_libraries(host_hfr_stuck_old_test PRIVATE m)
host_add_exe_test(host_hfr_stuck_control host_hfr_stuck_old_test)
set_tests_properties(host_hfr_stuck_control PROPERTIES WILL_FAIL TRUE)

# the control of the presenter's look at the display: hfr_test.c built against the rule before (the 2 s look alone)
add_executable(host_hfr_refresh_old_test tests/hfr_test.c hfr.c)
target_include_directories(host_hfr_refresh_old_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfr_refresh_old_test PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(host_hfr_refresh_old_test PRIVATE HFR_REFRESH_OLD)
target_link_libraries(host_hfr_refresh_old_test PRIVATE m)
host_add_exe_test(host_hfr_refresh_control host_hfr_refresh_old_test)
set_tests_properties(host_hfr_refresh_control PROPERTIES WILL_FAIL TRUE)

# The picture's scaling (scale.c): the sharp mode's filter and the whole-numbers size; scale_tool (png, bench) is a tool, not a test.
add_executable(host_scale_test tests/scale_test.c scale.c)
target_include_directories(host_scale_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_scale_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_scale_test PRIVATE SDL3::SDL3 m)
host_add_exe_test(host_scale host_scale_test)
add_executable(host_scale_tool tests/scale_tool.c scale.c)
target_include_directories(host_scale_tool PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_scale_tool PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_scale_tool PRIVATE SDL3::SDL3 m)

add_executable(host_keyboard_test tests/keyboard_test.c keyboard.c)
target_include_directories(host_keyboard_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_keyboard_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_keyboard_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_keyboard host_keyboard_test)

# The development reader's presses by the game's own VBlank (padvb.h, input.c's MH2_PAD_VB), and its control: the host's old rule, three VBlanks behind, must fail.
add_executable(host_input_sched_test tests/input_sched_test.c)
target_include_directories(host_input_sched_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_input_sched_test PRIVATE -Wall -Wextra -Werror)
host_add_exe_test(host_input_sched host_input_sched_test)
host_add_exe_test(host_input_sched_control host_input_sched_test control)
set_tests_properties(host_input_sched_control PROPERTIES WILL_FAIL TRUE)

# The development pin MH2_HFR_ALPHAS (hfpin.h, gs.c's hf_before_vsync): the pin parsed, and as the last word after a live match that made a plan of five pictures; its control (no pin after the live match) must fail.
add_executable(host_hfpin_test tests/hfpin_test.c)
target_include_directories(host_hfpin_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_hfpin_test PRIVATE -Wall -Wextra -Werror)
host_add_exe_test(host_hfpin host_hfpin_test)
host_add_exe_test(host_hfpin_control host_hfpin_test control)
set_tests_properties(host_hfpin_control PROPERTIES WILL_FAIL TRUE)

# The plain game's pause keys (pace.c): the pause on Pause, the step on Period, both off while the keyboard types.
add_executable(host_pace_test tests/pace_test.c pace.c)
target_include_directories(host_pace_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_pace_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_pace_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_pace host_pace_test)

# The camera on the right stick (camstick.c): the mapping of the stick to the D-pad.
add_executable(host_camstick_test tests/camstick_test.c camstick.c)
target_include_directories(host_camstick_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_camstick_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_camstick_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_camstick host_camstick_test)
# The host's own read of a gamepad (input.c, compiled into the test) under SDL's virtual devices: a standard gamepad, one whose D-pad is only a
# hat, and a plain joystick. MH2_RELEASE is set in every build: the test needs the part of input.c a player's build has. Its control (ctl)
# takes the D-pad's binding out of the first case, which must then fail.
add_executable(host_pad_virtual_test tests/pad_virtual_test.c)
target_compile_definitions(host_pad_virtual_test PRIVATE MH2_RELEASE=1)
target_include_directories(host_pad_virtual_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_pad_virtual_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_pad_virtual_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_pad_virtual host_pad_virtual_test)
host_add_exe_test(host_pad_virtual_ctl host_pad_virtual_test ctl)
set_tests_properties(host_pad_virtual_ctl PROPERTIES WILL_FAIL TRUE)
host_add_exe_test(host_pad_virtual_hatctl host_pad_virtual_test hatctl)
set_tests_properties(host_pad_virtual_hatctl PROPERTIES WILL_FAIL TRUE)
host_add_exe_test(host_pad_virtual_listctl host_pad_virtual_test listctl)
set_tests_properties(host_pad_virtual_listctl PROPERTIES WILL_FAIL TRUE)
# The texture packs list (packs.c): the folders, the file order, a Japanese name.
add_executable(host_packs_test tests/packs_test.c packs.c)
target_include_directories(host_packs_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_options(host_packs_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_packs_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_packs host_packs_test)

# A text pack's pack.ini (pc/ipc/packini.h) and the check of a chosen pack before the game starts (textpack.c).
add_executable(host_textpack_test tests/textpack_test.c ${MH2_TEXTPACK_SRCS} hostfs.c)
target_include_directories(host_textpack_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_textpack_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_textpack_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_textpack host_textpack_test)

# When mh2 adds --local-date to the core's arguments (core_args.c): play only.
add_executable(host_core_args_test tests/core_args_test.c core_args.c)
target_include_directories(host_core_args_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
host_add_exe_test(host_core_args host_core_args_test)

# Which core the host starts (core_kind.c): the content core's mark found in a file, across a chunk's edge too, and a control without it.
add_executable(host_core_kind_test tests/core_kind_test.c core_kind.c hostfs.c)
target_include_directories(host_core_kind_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_core_kind_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_core_kind_test PRIVATE SDL3::SDL3)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/core-kind-work")
host_add_exe_test(host_core_kind host_core_kind_test "${CMAKE_CURRENT_BINARY_DIR}/core-kind-work")

# mh2's files and environment with names outside the ANSI code page (hostfs.c): the word on the command line is three katakana,
# a folder, files, a variable and a renamed file carry it (on Windows through the wide calls).
add_executable(host_hostfs_test tests/hostfs_test.c hostfs.c)
target_include_directories(host_hostfs_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_hostfs_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_hostfs_test PRIVATE SDL3::SDL3)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/hostfs-work")
host_add_exe_test(host_hostfs host_hostfs_test "${CMAKE_CURRENT_BINARY_DIR}/hostfs-work" "テスト")

# The log's pipe (play.c): bytes left in the pipe after its reader has stopped are found in both sinks after the close; the control leaves the final
# drain out, so the same program fails (WILL_FAIL). The hooks are a development build's.


# The disc archive maker (arcmake.c, sha1.c, movietable.c) on fake discs made by the test itself, with nothing of the game in them.

# The settings table's writer (settings.c, the launcher's save): the file's other lines stay, a CRLF file stays CRLF, a value
# the command line gave is not saved over. settings.c is compiled into the test with stubs for the rest of the host.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/settings-writer")
add_executable(host_settings_writer_test tests/settings_writer_test.c settings.c hostfs.c packs.c launcher_text.c ${MH2_TEXTPACK_SRCS})
target_compile_definitions(host_settings_writer_test PRIVATE MH2_SETTINGS_TEST=1)
  target_compile_definitions(host_settings_writer_test PRIVATE MH2_RELEASE=1)
target_include_directories(host_settings_writer_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_settings_writer_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_settings_writer_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_settings_writer host_settings_writer_test "${CMAKE_CURRENT_BINARY_DIR}/settings-writer")

# The graphics cards' names (pc/gs/mh2gs_card.h), which the launcher and both renderers read alike; the control asks for the second of two equal cards by the first's.
add_executable(host_gpu_test tests/gpu_test.c gpu.c)
  target_compile_definitions(host_gpu_test PRIVATE MH2_RELEASE=1)
target_include_directories(host_gpu_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_gpu_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_gpu_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_gpu host_gpu_test)
host_add_exe_test(host_gpu_ctl host_gpu_test control)
set_tests_properties(host_gpu_ctl PROPERTIES WILL_FAIL TRUE)

# The Frontier controls setting (settings.c): auto follows the Frontier content, on and off as written, a saved off kept, and no
# translation twice (a recorded pad, a game played back and a command line that names the option are left as they are).
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/frontier-controls")
add_executable(host_frontier_controls_test tests/frontier_controls_test.c settings.c hostfs.c packs.c launcher_text.c ${MH2_TEXTPACK_SRCS})
target_compile_definitions(host_frontier_controls_test PRIVATE MH2_SETTINGS_TEST=1)
  target_compile_definitions(host_frontier_controls_test PRIVATE MH2_RELEASE=1)
target_include_directories(host_frontier_controls_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_frontier_controls_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_frontier_controls_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_frontier_controls host_frontier_controls_test "${CMAKE_CURRENT_BINARY_DIR}/frontier-controls")

# The menu stick and gamepad settings (settings.c): the core is given --menu-stick for a live pad only (a recorded pad, a game played back and a
# command line that names the option itself are left as they are), and the file's values are written and read back.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/menu-stick")
add_executable(host_menu_stick_test tests/menu_stick_test.c settings.c hostfs.c packs.c launcher_text.c ${MH2_TEXTPACK_SRCS})
target_compile_definitions(host_menu_stick_test PRIVATE MH2_SETTINGS_TEST=1)
  target_compile_definitions(host_menu_stick_test PRIVATE MH2_RELEASE=1)
target_include_directories(host_menu_stick_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_menu_stick_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_menu_stick_test PRIVATE SDL3::SDL3)
host_add_exe_test(host_menu_stick host_menu_stick_test "${CMAKE_CURRENT_BINARY_DIR}/menu-stick")

# The launcher's headless test (development builds): each case is a script of key presses and mouse clicks that mh2 runs on SDL's
# dummy video driver and software renderer; the pictures are read back to hashes, and the mh2.ini it wrote is compared.

# When the launcher appears (launcher.c): never in an automated run, never with --no-launcher, only with an archive. launcher.c
# and settings.c are compiled into the test with stubs for the window.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/launcher-wanted")
add_executable(host_launcher_wanted_test tests/launcher_wanted_test.c launcher.c gpu.c launcher_make.c launcher_build.c arcmake.c sha1.c movietable.c movielib.c settings.c hostfs.c packs.c launcher_text.c ${MH2_TEXTPACK_SRCS})
target_compile_definitions(host_launcher_wanted_test PRIVATE MH2_SETTINGS_TEST=1)
  target_compile_definitions(host_launcher_wanted_test PRIVATE MH2_RELEASE=1)
target_include_directories(host_launcher_wanted_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_BINARY_DIR}" "${MH2_ROOT}/pc")
target_compile_options(host_launcher_wanted_test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(host_launcher_wanted_test PRIVATE SDL3::SDL3 $<$<NOT:$<PLATFORM_ID:Windows>>:m>)
host_add_exe_test(host_launcher_wanted host_launcher_wanted_test "${CMAKE_CURRENT_BINARY_DIR}/launcher-wanted")

# The Frontier reader's tests (development builds): the decoders on synthetic files made by the test itself (no game data), and the
# tool that runs the reader over a real client folder (mhf_tool: it prints counts and hashes and writes nothing).
