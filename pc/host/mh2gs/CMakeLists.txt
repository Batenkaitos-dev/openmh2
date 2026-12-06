# The renderer, mh2gs: pc/gs (the bridge, unchanged) with paraLLEl-GS, Granite and volk, in a
# directory of its own so that their warnings are off here only (R7 is about the port's own code: mh2's C
# in pc/host keeps -Wall -Wextra -Werror). Granite asks for CMake 2.8: no compatibility warning.
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
string(APPEND CMAKE_C_FLAGS " -w")
string(APPEND CMAKE_CXX_FLAGS " -w")
add_subdirectory("${MH2_ROOT}/pc/gs" gs-parallel)

# The texture keys and the dump (pc/gs/mh2tex.cpp), without a GPU.
find_package(Threads REQUIRED)
add_executable(host_mh2tex_test "${MH2_ROOT}/pc/gs/tests/mh2tex_test.cpp"
               "${MH2_ROOT}/pc/gs/mh2tex.cpp")
target_link_libraries(host_mh2tex_test PRIVATE parallel-gs Threads::Threads)
target_include_directories(host_mh2tex_test PRIVATE "${MH2_ROOT}/pc/gs")
set_target_properties(host_mh2tex_test PROPERTIES CXX_STANDARD 14)
host_add_exe_test(host_mh2tex host_mh2tex_test "${CMAKE_BINARY_DIR}")

# The renderer's save state (mh2gs_state_get/_set) through the library's own API, with the library's sources
# built into the test (a copy of the exe in a temporary folder, MH2_TEST_COPY, has no mh2gs.dll beside it); it
# needs a GPU, so it is skipped (exit 77) where mh2gs finds none.
add_executable(host_mh2gs_state_test "${MH2_ROOT}/pc/gs/tests/mh2gs_state_test.cpp"
               "${MH2_ROOT}/pc/gs/mh2gs.cpp" "${MH2_ROOT}/pc/gs/mh2tex.cpp"
               "${MH2_ROOT}/pc/gs/mh2interp.cpp")
target_link_libraries(host_mh2gs_state_test PRIVATE parallel-gs Threads::Threads)
target_include_directories(host_mh2gs_state_test PRIVATE "${MH2_ROOT}/pc/gs")
set_target_properties(host_mh2gs_state_test PROPERTIES CXX_STANDARD 14)
if(MINGW)
    target_link_options(host_mh2gs_state_test PRIVATE -static)   # as mh2gs: no libc++ DLLs beside it
endif()
host_add_exe_test(host_mh2gs_state host_mh2gs_state_test)
set_tests_properties(host_mh2gs_state PROPERTIES SKIP_RETURN_CODE 77)

# The graphics memory above 4 MB: block pointers of 16384 or more (the bank, patch 0006 of paraLLEl-GS), drawn at 8 MB from
# streams the test makes, and the same streams as a renderer that ignored the bank would see them (the control). A GPU
# is needed: skipped (exit 77) where mh2gs finds none.
add_executable(host_mh2gs_bank_test "${MH2_ROOT}/pc/gs/tests/mh2gs_bank_test.cpp"
               "${MH2_ROOT}/pc/gs/mh2gs.cpp" "${MH2_ROOT}/pc/gs/mh2tex.cpp"
               "${MH2_ROOT}/pc/gs/mh2interp.cpp")
target_link_libraries(host_mh2gs_bank_test PRIVATE parallel-gs Threads::Threads)
target_include_directories(host_mh2gs_bank_test PRIVATE "${MH2_ROOT}/pc/gs")
set_target_properties(host_mh2gs_bank_test PROPERTIES CXX_STANDARD 14)
if(MINGW)
    target_link_options(host_mh2gs_bank_test PRIVATE -static)
endif()
host_add_exe_test(host_mh2gs_bank host_mh2gs_bank_test)
set_tests_properties(host_mh2gs_bank PROPERTIES SKIP_RETURN_CODE 77)
host_add_exe_test(host_mh2gs_bank_control host_mh2gs_bank_test control)
set_tests_properties(host_mh2gs_bank_control PROPERTIES SKIP_RETURN_CODE 77)
host_add_exe_test(host_mh2gs_bank_noreload host_mh2gs_bank_test noreload)
set_tests_properties(host_mh2gs_bank_noreload PROPERTIES SKIP_RETURN_CODE 77)

# The in-between picture's parser, matcher and substitution (pc/gs/mh2interp.cpp), without a GPU.
add_executable(host_mh2interp_test "${MH2_ROOT}/pc/gs/tests/mh2interp_test.cpp"
               "${MH2_ROOT}/pc/gs/mh2interp.cpp")
target_include_directories(host_mh2interp_test PRIVATE "${MH2_ROOT}/pc/gs")
set_target_properties(host_mh2interp_test PROPERTIES CXX_STANDARD 14)
host_add_exe_test(host_mh2interp host_mh2interp_test)

# The warm-up exemption's rule (pc/gs/mh2gs_warm.hpp), without a GPU; the control runs a case with the exemption
# off, whose checks must then fail.
add_executable(host_mh2gs_warm_test "${MH2_ROOT}/pc/gs/tests/mh2gs_warm_test.cpp")
target_include_directories(host_mh2gs_warm_test PRIVATE "${MH2_ROOT}/pc/gs")
set_target_properties(host_mh2gs_warm_test PROPERTIES CXX_STANDARD 14)
host_add_exe_test(host_mh2gs_warm host_mh2gs_warm_test)
host_add_exe_test(host_mh2gs_warm_control host_mh2gs_warm_test control)

# The pipeline cache's file (pc/gs/mh2gs_pcache.hpp), without a GPU; the control leaves the second write out, whose
# checks must then fail.
add_executable(host_mh2gs_pcache_test "${MH2_ROOT}/pc/gs/tests/mh2gs_pcache_test.cpp")
target_include_directories(host_mh2gs_pcache_test PRIVATE "${MH2_ROOT}/pc/gs")
set_target_properties(host_mh2gs_pcache_test PROPERTIES CXX_STANDARD 14)
host_add_exe_test(host_mh2gs_pcache host_mh2gs_pcache_test)
host_add_exe_test(host_mh2gs_pcache_control host_mh2gs_pcache_test control)

# The room of the moments' records (pc/gs/mh2gs_pool.hpp), without a GPU; the control runs a case with the pool
# off, whose checks must then fail.
add_executable(host_mh2gs_pool_test "${MH2_ROOT}/pc/gs/tests/mh2gs_pool_test.cpp")
target_include_directories(host_mh2gs_pool_test PRIVATE "${MH2_ROOT}/pc/gs")
set_target_properties(host_mh2gs_pool_test PROPERTIES CXX_STANDARD 14)
host_add_exe_test(host_mh2gs_pool host_mh2gs_pool_test)
host_add_exe_test(host_mh2gs_pool_control host_mh2gs_pool_test control)

# The choice of an in-between picture's stream (pc/gs/mh2gs_feed.hpp), without a GPU, built as a development build
# and with MH2_RELEASE: the same choice in both; the control runs the release form against the older choice, whose checks must
# then fail.
add_executable(host_mh2gs_feed_test "${MH2_ROOT}/pc/gs/tests/mh2gs_feed_test.cpp")
target_include_directories(host_mh2gs_feed_test PRIVATE "${MH2_ROOT}/pc/gs")
set_target_properties(host_mh2gs_feed_test PROPERTIES CXX_STANDARD 14)
host_add_exe_test(host_mh2gs_feed host_mh2gs_feed_test)
add_executable(host_mh2gs_feed_rel_test "${MH2_ROOT}/pc/gs/tests/mh2gs_feed_test.cpp")
target_include_directories(host_mh2gs_feed_rel_test PRIVATE "${MH2_ROOT}/pc/gs")
target_compile_definitions(host_mh2gs_feed_rel_test PRIVATE MH2_RELEASE=1)
set_target_properties(host_mh2gs_feed_rel_test PROPERTIES CXX_STANDARD 14)
host_add_exe_test(host_mh2gs_feed_rel host_mh2gs_feed_rel_test)
host_add_exe_test(host_mh2gs_feed_rel_control host_mh2gs_feed_rel_test control)

# The vertex worker's buffers read only through mh2gs_pic (pc/gs/mh2gs_pic.hpp), without a GPU, in both forms: a step the
# worker was not started for, or another step's buffer, is refused, and a buffer is handed out after its wait; the control runs the
# cases against the direct read as it was, whose checks must then fail.
add_executable(host_mh2gs_pic_test "${MH2_ROOT}/pc/gs/tests/mh2gs_pic_test.cpp")
target_include_directories(host_mh2gs_pic_test PRIVATE "${MH2_ROOT}/pc/gs")
set_target_properties(host_mh2gs_pic_test PROPERTIES CXX_STANDARD 14)
host_add_exe_test(host_mh2gs_pic host_mh2gs_pic_test)
add_executable(host_mh2gs_pic_rel_test "${MH2_ROOT}/pc/gs/tests/mh2gs_pic_test.cpp")
target_include_directories(host_mh2gs_pic_rel_test PRIVATE "${MH2_ROOT}/pc/gs")
target_compile_definitions(host_mh2gs_pic_rel_test PRIVATE MH2_RELEASE=1)
set_target_properties(host_mh2gs_pic_rel_test PROPERTIES CXX_STANDARD 14)
host_add_exe_test(host_mh2gs_pic_rel host_mh2gs_pic_rel_test)
host_add_exe_test(host_mh2gs_pic_rel_control host_mh2gs_pic_rel_test control)
