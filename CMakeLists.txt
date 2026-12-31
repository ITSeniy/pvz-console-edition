# pvz-console-edition - ReXGlue Recompiled Project
#
# SDK boilerplate is pinned alongside the project; guest code is generated.

cmake_minimum_required(VERSION 3.25)
project(pvz-console-edition VERSION 0.8.1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Some Xcode versions, 16.4 among them, still gate std::jthread and std::stop_token.
if(APPLE)
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("
        #include <stop_token>
        #include <thread>
        int main() { std::jthread thread([](std::stop_token) {}); }" PVZ_HAS_JTHREAD)
    if(NOT PVZ_HAS_JTHREAD)
        add_compile_definitions(_LIBCPP_ENABLE_EXPERIMENTAL)
    endif()
endif()

# Keep the generated guest symbols and internal target name stable.
set(REXGLUE_HOST_TARGET pvz)
include(cmake/rexglue.cmake)
include(cmake/arm64.cmake)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    config/game.lock.json metadata/icons/app.ico metadata/icons/game.png)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/config/game.lock.json" PVZ_GAME_LOCK)
foreach(key title_id xex_sha256 main_pak_sha256 en_pak_sha256)
    string(JSON PVZ_${key} GET "${PVZ_GAME_LOCK}" ${key})
endforeach()
configure_file(src/game_content_lock.h.in ${CMAKE_CURRENT_BINARY_DIR}/game_content_lock.h @ONLY)

# Sources
set(PVZ_SOURCES
    src/native/b001_widget.cpp
    src/native/b009_sexy_app.cpp
    src/native/b020_resource_manager.cpp
    src/native/b028_parsers.cpp
    src/native/b036_sexy_perf.cpp
    src/native/b037_hesitation.cpp
    src/native/b038_attachment.cpp
    src/native/b040_more_games.cpp
    src/native/b006_profiles.cpp
    src/native/b012_menu.cpp
    src/native/b035_cut_scene.cpp
    src/native/b039_title_screen.cpp
    src/native/b002_gamepad.cpp
    src/native/b003_widget_container.cpp
    src/native/b005_scrollbar.cpp
    src/native/b008_dialog.cpp
    src/game/Dialog.cpp
    src/game/Gamepad.cpp
    src/game/GamepadControls.cpp
    src/native/gamepad_draw.cpp
    src/native/b014_buttons.cpp
    src/native/b018_edit_widget.cpp
    src/native/b010_data.cpp
    src/native/b013_widget_manager.cpp
    src/native/b017_bigint.cpp
    src/native/replacement.cpp
    src/native/render_trace.cpp
    src/native/render_seam_trace.cpp
    src/native/diagnostic_policy.cpp
    src/render/xenos_common.cpp
    src/render/native_renderer.cpp
    src/render/d3d12_backend.cpp
    src/render/vulkan_backend.cpp
    src/io/pak_reader.cpp
    src/io/asset_vfs.cpp
    src/io/save_storage.cpp
    src/io/io_seam.cpp
    src/native/tool_rect.cpp
    src/native/pixel_to_grid_x.cpp
    src/gamepad_repeat.cpp
    src/main.cpp
    src/recomplauncher.cpp
    src/recomp_achievements.cpp
    src/crt_compat.cpp
    src/camera_compat.cpp
    src/mouse_bridge.cpp
    src/challenge_mouse.cpp
    src/bonus_games.cpp
    src/service_mouse.cpp
    src/frame_capture.cpp
    src/hitch_profiler.cpp
    src/input_replay.cpp
    src/deterministic_replay.cpp
    src/state_dump.cpp
    src/replay_fixtures.cpp
    src/input/input_backend.cpp
    src/input/xinput_seam.cpp
    src/net/udp_socket.cpp
    src/net/net_protocol.cpp
    src/net/net_transport.cpp
    src/net/steam_loader.cpp
    src/net/steam_transport.cpp
    src/net/state_hash.cpp
    src/net/lockstep_session.cpp
    src/net/net_input_bridge.cpp
    src/net/lan_discovery.cpp
    src/net/nat_traversal.cpp
    src/net/lobby.cpp
    src/net/net_lobby_ui.cpp
    src/windows_identity.cpp
    src/linux_desktop.cpp
    src/display_sync.cpp
    src/game_settings.cpp
    src/achievement_catalog.cpp
    src/achievement_ui.cpp
    src/key_bindings.cpp
    src/render_scale.cpp
    src/native_layers.cpp
    src/pc_menus.cpp
    src/game_edition.cpp
    src/controller_assets.cpp
    src/pc_game_fixes.cpp
    src/audio_fixes.cpp
    src/audio_diagnostics.cpp
    src/audio/audio_seam.cpp
    src/audio/xma_decoder.cpp
    src/audio/xm_decoder.cpp
    src/audio/ogg_decoder.cpp
    src/audio/sdl_mixer.cpp
    src/seed_image_fixes.cpp
    src/startup_video.cpp
)

# Only this translation unit needs access to ReXGlue 0.10.0's catalog and its lock.
if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    set_source_files_properties(src/achievement_catalog.cpp PROPERTIES COMPILE_OPTIONS "/clang:-fno-access-control")
else()
    set_source_files_properties(src/achievement_catalog.cpp PROPERTIES COMPILE_OPTIONS "-fno-access-control")
endif()

# T21 composes with the existing hooks through private names in these TUs.
# Their bodies and the T14 on-disk schema remain unchanged.
set_source_files_properties(src/native/render_trace.cpp PROPERTIES COMPILE_DEFINITIONS
    "sub_824A7190=t21_original_root;sub_8249C4E0=t21_original_clip;HoldRenderUpdate=T14HoldRenderUpdate;RenderClockSeconds=T14RenderClockSeconds")
# Present chain: render_seam_trace.cpp (T21 counters) -> frame_capture.cpp
# (T22 step capture) -> startup_video.cpp (paced body). One hook per address.
set_source_files_properties(src/startup_video.cpp PROPERTIES COMPILE_DEFINITIONS
    "sub_822B2138=pvz_present_body;sub_822DB228=pvz_wmv_create_body;sub_822DAC58=pvz_wmv_render_body")
set_source_files_properties(src/audio_diagnostics.cpp PROPERTIES COMPILE_DEFINITIONS
    "__imp__XAudioSubmitRenderDriverFrame=pvz_xaudio_submit_body")

# T30 audio seam wrappers on generated guest audio & FMOD functions (non-invasive to generated/).
set_source_files_properties(generated/default/pvz_recomp.0.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82592D90=pvz_orig_82592D90")
set_source_files_properties(generated/default/pvz_recomp.7.cpp PROPERTIES COMPILE_DEFINITIONS "sub_821C7638=pvz_orig_821C7638")
set_source_files_properties(generated/default/pvz_recomp.8.cpp PROPERTIES COMPILE_DEFINITIONS "sub_825580C0=pvz_orig_825580C0")
set_source_files_properties(generated/default/pvz_recomp.11.cpp PROPERTIES COMPILE_DEFINITIONS "sub_8254A668=pvz_orig_8254A668")
set_source_files_properties(generated/default/pvz_recomp.15.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82558BB0=pvz_orig_82558BB0")
set_source_files_properties(generated/default/pvz_recomp.16.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82558668=pvz_orig_82558668")
set_source_files_properties(generated/default/pvz_recomp.17.cpp PROPERTIES COMPILE_DEFINITIONS "sub_823B7700=pvz_orig_823B7700")
set_source_files_properties(generated/default/pvz_recomp.33.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82559C10=pvz_orig_82559C10")
set_source_files_properties(generated/default/pvz_recomp.35.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82558418=pvz_orig_82558418")
set_source_files_properties(generated/default/pvz_recomp.37.cpp PROPERTIES COMPILE_DEFINITIONS "sub_825587E0=pvz_orig_825587E0;sub_823B76A0=pvz_orig_823B76A0")
set_source_files_properties(generated/default/pvz_recomp.38.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82557FE8=pvz_orig_82557FE8")
set_source_files_properties(generated/default/pvz_recomp.39.cpp PROPERTIES COMPILE_DEFINITIONS "sub_8254A7B8=pvz_orig_8254A7B8")
set_source_files_properties(generated/default/pvz_recomp.43.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82558A50=pvz_orig_82558A50")
set_source_files_properties(generated/default/pvz_recomp.50.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82592BD8=pvz_orig_82592BD8;sub_82557E78=pvz_orig_82557E78")
set_source_files_properties(generated/default/pvz_recomp.58.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82558288=pvz_orig_82558288")
set_source_files_properties(generated/default/pvz_recomp.60.cpp PROPERTIES COMPILE_DEFINITIONS "sub_8254A2E8=pvz_orig_8254A2E8;sub_8254A4E8=pvz_orig_8254A4E8")
set_source_files_properties(generated/default/pvz_recomp.62.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82558898=pvz_orig_82558898;sub_823B7AD0=pvz_orig_823B7AD0")
set_source_files_properties(generated/default/pvz_recomp.64.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82592DF0=pvz_orig_82592DF0")
set_source_files_properties(generated/default/pvz_recomp.73.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82593148=pvz_orig_82593148")
set_source_files_properties(generated/default/pvz_recomp.74.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82592E90=pvz_orig_82592E90")
set_source_files_properties(generated/default/pvz_recomp.84.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82593038=pvz_orig_82593038")
set_source_files_properties(generated/default/pvz_recomp.86.cpp PROPERTIES COMPILE_DEFINITIONS "sub_823B7A20=pvz_orig_823B7A20")
set_source_files_properties(generated/default/pvz_recomp.87.cpp PROPERTIES COMPILE_DEFINITIONS "sub_824E50C0=pvz_orig_824E50C0")
set_source_files_properties(generated/default/pvz_recomp.88.cpp PROPERTIES COMPILE_DEFINITIONS "sub_825584D8=pvz_orig_825584D8")
set_source_files_properties(generated/default/pvz_recomp.89.cpp PROPERTIES COMPILE_DEFINITIONS "sub_823B78E0=pvz_orig_823B78E0")
set_source_files_properties(generated/default/pvz_recomp.90.cpp PROPERTIES COMPILE_DEFINITIONS "sub_822DAC48=pvz_orig_822DAC48")
set_source_files_properties(generated/default/pvz_recomp.94.cpp PROPERTIES COMPILE_DEFINITIONS "sub_821C81F0=pvz_orig_821C81F0")
set_source_files_properties(generated/default/pvz_recomp.95.cpp PROPERTIES COMPILE_DEFINITIONS "sub_8254ACD8=pvz_orig_8254ACD8;sub_8254A360=pvz_orig_8254A360;sub_82592E58=pvz_orig_82592E58")
set_source_files_properties(generated/default/pvz_recomp.97.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82592FB8=pvz_orig_82592FB8")
set_source_files_properties(generated/default/pvz_recomp.103.cpp PROPERTIES COMPILE_DEFINITIONS "sub_823B7A38=pvz_orig_823B7A38;sub_823B79A8=pvz_orig_823B79A8")
set_source_files_properties(generated/default/pvz_recomp.106.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82592F48=pvz_orig_82592F48;sub_82558AE8=pvz_orig_82558AE8")
set_source_files_properties(generated/default/pvz_recomp.107.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82592AF8=pvz_orig_82592AF8")
set_source_files_properties(generated/default/pvz_recomp.109.cpp PROPERTIES COMPILE_DEFINITIONS "sub_823B7520=pvz_orig_823B7520")
set_source_files_properties(generated/default/pvz_recomp.110.cpp PROPERTIES COMPILE_DEFINITIONS "sub_8254ABD8=pvz_orig_8254ABD8;sub_8254A558=pvz_orig_8254A558;sub_8254A3C0=pvz_orig_8254A3C0;sub_82558978=pvz_orig_82558978")
set_source_files_properties(generated/default/pvz_recomp.111.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82592B80=pvz_orig_82592B80")
set_source_files_properties(generated/default/pvz_recomp.112.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82557F50=pvz_orig_82557F50")
set_source_files_properties(generated/default/pvz_recomp.113.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82558598=pvz_orig_82558598")
set_source_files_properties(generated/default/pvz_recomp.116.cpp PROPERTIES COMPILE_DEFINITIONS "sub_82558DE0=pvz_orig_82558DE0")
set_source_files_properties(src/frame_capture.cpp PROPERTIES COMPILE_DEFINITIONS
    "sub_822B2138=pvz_present_capture;t22_original_present=pvz_present_body")
set_source_files_properties(src/native/b020_resource_manager.cpp PROPERTIES COMPILE_DEFINITIONS
    "sub_824BEE48=t21_original_alpha_grid;sub_824BF168=t21_original_alpha")
set_source_files_properties(src/controller_assets.cpp PROPERTIES COMPILE_DEFINITIONS
    "sub_824B2D20=pvz_controller_readfile;__imp__sub_824B2D20=pvz_io_readfile_next")
set_source_files_properties(src/game_settings.cpp PROPERTIES COMPILE_DEFINITIONS
    "sub_821AFCA0=pvz_settings_check_license;__imp__sub_821AFCA0=pvz_io_check_license_next")

if(WIN32)
    enable_language(RC)
    if(PROJECT_VERSION_TWEAK STREQUAL "")
        set(PROJECT_VERSION_TWEAK 0)
    endif()
    configure_file(resources/app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/app.rc @ONLY)
    add_executable(pvz WIN32 ${PVZ_SOURCES})
    target_sources(pvz PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/app.rc)
    target_link_libraries(pvz PRIVATE bcrypt advapi32 comdlg32 windowscodecs ole32 ws2_32)
else()
    add_executable(pvz ${PVZ_SOURCES})
endif()
if(APPLE)
    set(pvz_app_name "Plants vs. Zombies - Console Edition")
    set(pvz_icon "${CMAKE_CURRENT_BINARY_DIR}/PvZ.icns")
    add_custom_command(OUTPUT "${pvz_icon}"
        COMMAND "${CMAKE_COMMAND}" "-Dinput=${CMAKE_CURRENT_SOURCE_DIR}/metadata/icons/game.png"
            "-Doutput=${pvz_icon}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/macos-icon.cmake"
        DEPENDS metadata/icons/game.png cmake/macos-icon.cmake VERBATIM)
    set_source_files_properties("${pvz_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(pvz PRIVATE "${pvz_icon}")
    set_target_properties(pvz PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME "${pvz_app_name}"
        MACOSX_BUNDLE_BUNDLE_NAME "${pvz_app_name}"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.itseniy.pvz-console-edition"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE PvZ.icns)
else()
    set_target_properties(pvz PROPERTIES OUTPUT_NAME "pvz-console-edition")
endif()
# The SDK builds its runtime with SSE4.1, but adds that flag only for GNU-style
# compilers; clang-cl would otherwise emulate SSSE3/SSE4.1 vector operations
# in the recompiled code through SSE2. RelWithDebInfo also limits inlining
# (/Ob1), which the many small recompiled helpers depend on.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC"
   AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    target_compile_options(pvz PRIVATE -msse4.1 /Ob2)
endif()
target_include_directories(pvz PRIVATE ${CMAKE_CURRENT_BINARY_DIR} src)
# Match the MSVC command-line dialect when CMake would pick clang.exe.
if(WIN32 AND CMAKE_CXX_COMPILER MATCHES "clang-cl(\\.exe)?$")
    set(CMAKE_C_COMPILER "${CMAKE_CXX_COMPILER}")
endif()
enable_language(C)
add_subdirectory(third_party/recomp-achievements)
target_link_libraries(pvz PRIVATE rl_achievements)
target_compile_definitions(pvz PRIVATE PVZ_APP_VERSION="${PROJECT_VERSION}")
if(UNIX AND NOT APPLE)
    find_path(PVZ_RENDERDOC_INCLUDE_DIR renderdoc_app.h
        HINTS "${CMAKE_PREFIX_PATH}/include/renderdoc"
              "${CMAKE_CURRENT_SOURCE_DIR}/tools/rexglue-sdk/linux-amd64/include/renderdoc")
    if(PVZ_RENDERDOC_INCLUDE_DIR)
        target_include_directories(pvz PRIVATE "${PVZ_RENDERDOC_INCLUDE_DIR}")
    endif()
    find_path(PVZ_WAYLAND_INCLUDE_DIR wayland-client.h)
    if(NOT PVZ_WAYLAND_INCLUDE_DIR)
        target_include_directories(pvz AFTER PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/render/linux_wsi_shims")
    endif()
    target_link_libraries(pvz PRIVATE ${CMAKE_DL_LIBS})
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(achievement_catalog_test tests/achievement_catalog_test.cpp src/achievement_catalog.cpp)
    target_include_directories(achievement_catalog_test PRIVATE src)
    target_link_libraries(achievement_catalog_test PRIVATE rex::runtime)
    rexglue_apply_target_settings(achievement_catalog_test)
    add_test(NAME achievement_catalog COMMAND achievement_catalog_test)
    add_executable(recomp_achievements_test tests/recomp_achievements_test.cpp src/recomp_achievements.cpp)
    target_include_directories(recomp_achievements_test PRIVATE src)
    target_link_libraries(recomp_achievements_test PRIVATE rex::runtime rl_achievements)
    rexglue_apply_target_settings(recomp_achievements_test)
    add_test(NAME recomp_achievements COMMAND recomp_achievements_test)
    set_tests_properties(recomp_achievements PROPERTIES
        ENVIRONMENT "RL_SESSION=;RL_ACH_TEST=1;RL_ACH_TEST_LOG=recomp-achievements-test.log")
    add_executable(render_resource_test tests/render_resource_test.cpp)
    target_include_directories(render_resource_test PRIVATE src)
    target_link_libraries(render_resource_test PRIVATE rex::runtime)
    rexglue_apply_target_settings(render_resource_test)
    add_test(NAME render_resource_identity COMMAND render_resource_test)
    add_executable(native_render_test tests/native_render_test.cpp src/render/xenos_common.cpp)
    target_include_directories(native_render_test PRIVATE src)
    add_test(NAME native_render COMMAND native_render_test)
    add_executable(native_io_test tests/native_io_test.cpp
        src/io/pak_reader.cpp src/io/asset_vfs.cpp src/io/save_storage.cpp)
    target_include_directories(native_io_test PRIVATE src)
    target_link_libraries(native_io_test PRIVATE rex::runtime)
    rexglue_apply_target_settings(native_io_test)
    add_test(NAME native_io COMMAND native_io_test ${CMAKE_CURRENT_SOURCE_DIR}/assets)
    add_executable(native_replacement_test tests/native_replacement_test.cpp)
    target_include_directories(native_replacement_test PRIVATE src)
    add_test(NAME native_replacement COMMAND native_replacement_test)
    add_executable(typed_replacement_test tests/typed_replacement_test.cpp)
    target_include_directories(typed_replacement_test PRIVATE src)
    add_test(NAME typed_replacement COMMAND typed_replacement_test)
    find_program(PVZ_POWERSHELL NAMES pwsh powershell)
    if(PVZ_POWERSHELL)
        add_executable(smoke_rotation_helper tests/smoke_rotation_helper.cpp)
        add_test(NAME smoke_rotation COMMAND ${PVZ_POWERSHELL} -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke_rotation_test.ps1
            -Source ${CMAKE_CURRENT_SOURCE_DIR} -Helper $<TARGET_FILE:smoke_rotation_helper>
            -Output ${CMAKE_CURRENT_BINARY_DIR})
        add_test(NAME native_proof_parser COMMAND ${PVZ_POWERSHELL} -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/scripts/run_native_proof.ps1 -SelfTest)
    endif()
    add_executable(portable_hash_test tests/portable_hash_test.cpp)
    target_include_directories(portable_hash_test PRIVATE src)
    add_test(NAME portable_hash COMMAND portable_hash_test)
    add_test(NAME guest_barriers COMMAND ${CMAKE_COMMAND}
        -Dscript=${CMAKE_CURRENT_SOURCE_DIR}/cmake/guest-barriers.cmake
        -Dwork=${CMAKE_CURRENT_BINARY_DIR}/guest-barriers-test
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/guest_barriers_test.cmake)
    add_executable(xbox_layout_test tests/xbox_layout_test.cpp)
    target_include_directories(xbox_layout_test PRIVATE src
        $<TARGET_PROPERTY:rex::runtime,INTERFACE_INCLUDE_DIRECTORIES>)
    add_test(NAME xbox_layout COMMAND xbox_layout_test)
    add_executable(mouse_input_test tests/mouse_input_test.cpp)
    target_include_directories(mouse_input_test PRIVATE src)
    add_test(NAME mouse_input COMMAND mouse_input_test)
    add_executable(widget_tree_test tests/widget_tree_test.cpp)
    target_include_directories(widget_tree_test PRIVATE src)
    add_test(NAME widget_tree COMMAND widget_tree_test)
    add_executable(cheats_test tests/cheats_test.cpp)
    target_include_directories(cheats_test PRIVATE src)
    add_test(NAME cheats COMMAND cheats_test)
    add_executable(replay_event_test tests/replay_event_test.cpp)
    target_include_directories(replay_event_test PRIVATE src)
    add_test(NAME replay_event COMMAND replay_event_test ${CMAKE_CURRENT_SOURCE_DIR}/tests/replays)
    add_executable(native_audio_test
        tests/native_audio_test.cpp
        src/audio/xma_decoder.cpp
        src/audio/xm_decoder.cpp
        src/audio/ogg_decoder.cpp
        src/audio/sdl_mixer.cpp)
    target_include_directories(native_audio_test PRIVATE src)
    target_link_libraries(native_audio_test PRIVATE rex::runtime)
    rexglue_apply_target_settings(native_audio_test)
    add_test(NAME native_audio COMMAND native_audio_test)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME recomplauncher_profile COMMAND ${Python3_EXECUTABLE} -I
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/recomplauncher_test.py)
        add_test(NAME frame_compare COMMAND ${Python3_EXECUTABLE} -I
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_frames_test.py)
        add_test(NAME render_seam_parser COMMAND ${Python3_EXECUTABLE} -I
            ${CMAKE_CURRENT_SOURCE_DIR}/scripts/analyze_render_seam.py --self-test)
        add_test(NAME render_seam_static COMMAND ${Python3_EXECUTABLE} -I
            ${CMAKE_CURRENT_SOURCE_DIR}/scripts/analyze_render_seam.py --check)
        add_test(NAME audio_seam_static COMMAND ${Python3_EXECUTABLE} -I
            ${CMAKE_CURRENT_SOURCE_DIR}/scripts/analyze_audio_seam.py --check)
        if(WIN32)
            add_test(NAME recomplauncher_setup COMMAND ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/recomplauncher_test.py $<TARGET_FILE:pvz>)
            add_test(NAME render_diagnostics COMMAND ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/render_diagnostics_test.py
                $<TARGET_FILE:pvz> ${CMAKE_CURRENT_SOURCE_DIR}/assets)
        endif()
        add_test(NAME render_trace_parser COMMAND ${Python3_EXECUTABLE} -I
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_render_traces.py --self-test)
        file(GLOB PVZ_SYNTHETIC_GENERATED CONFIGURE_DEPENDS generated/default/pvz_recomp.*.cpp)
        add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/b001_originals.cpp
            COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tests/b001_synthetic_sources.py
                ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/b001_originals.cpp
            DEPENDS tests/b001_synthetic_sources.py tests/b001_synthetic_test.cpp
                src/native/b001_widget.cpp src/native/replacement.h src/xbox/Widget.h
                .cache/pvz-image.bin ${PVZ_SYNTHETIC_GENERATED})
        add_executable(b001_synthetic_test tests/b001_synthetic_test.cpp ${CMAKE_CURRENT_BINARY_DIR}/b001_originals.cpp)
        target_include_directories(b001_synthetic_test PRIVATE src generated/default)
        target_link_libraries(b001_synthetic_test PRIVATE rex::runtime)
        rexglue_apply_target_settings(b001_synthetic_test)
        add_test(NAME b001_synthetic COMMAND b001_synthetic_test ${CMAKE_CURRENT_BINARY_DIR}/b001_synthetic.json)
        foreach(batch b002 b003 b005 b008 b009 b010 b013 b014 b017 b018 b020 b028 b006 b012)
            file(GLOB batch_sources RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} src/native/${batch}_*.cpp)
            list(LENGTH batch_sources batch_source_count)
            if(NOT batch_source_count EQUAL 1)
                message(FATAL_ERROR "Expected one native source for ${batch}")
            endif()
            list(GET batch_sources 0 batch_source)
            file(GLOB PVZ_T15_LAYOUTS CONFIGURE_DEPENDS src/xbox/*.h)
            add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${batch}_originals.cpp
                COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tests/batch_synthetic_sources.py
                    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/${batch}_originals.cpp ${batch}
                DEPENDS tests/batch_synthetic_sources.py tests/batch_synthetic.h tests/${batch}_synthetic_test.cpp
                    ${batch_source} src/native/replacement.h ${PVZ_T15_LAYOUTS}
                    .cache/pvz-image.bin ${PVZ_SYNTHETIC_GENERATED})
            add_executable(${batch}_synthetic_test tests/${batch}_synthetic_test.cpp ${CMAKE_CURRENT_BINARY_DIR}/${batch}_originals.cpp)
            target_include_directories(${batch}_synthetic_test PRIVATE src generated/default)
            target_link_libraries(${batch}_synthetic_test PRIVATE rex::runtime)
            rexglue_apply_target_settings(${batch}_synthetic_test)
            add_test(NAME ${batch}_synthetic COMMAND ${batch}_synthetic_test ${CMAKE_CURRENT_BINARY_DIR}/${batch}_synthetic.json)
            set_tests_properties(${batch}_synthetic PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        endforeach()
        add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/b008_calls.inc
            COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tests/batch_synthetic_sources.py
                ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/b008_calls.inc b008 calls
            DEPENDS tests/batch_synthetic_sources.py src/native/b008_dialog.cpp ${PVZ_SYNTHETIC_GENERATED})
        add_executable(b008_calls_test tests/b008_calls_test.cpp ${CMAKE_CURRENT_BINARY_DIR}/b008_calls.inc)
        target_include_directories(b008_calls_test PRIVATE src generated/default ${CMAKE_CURRENT_BINARY_DIR})
        target_link_libraries(b008_calls_test PRIVATE rex::runtime)
        rexglue_apply_target_settings(b008_calls_test)
        add_test(NAME b008_calls COMMAND b008_calls_test)
        set_tests_properties(b008_calls PROPERTIES TIMEOUT 20)
        add_test(NAME input_audit_manifest COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/input_audit_manifest_test.py)
        add_test(NAME state_dump_compare COMMAND ${Python3_EXECUTABLE} -I
            ${CMAKE_CURRENT_SOURCE_DIR}/scripts/compare_state_dumps.py --self-test)
    endif()
    add_executable(gamepad_update_test tests/gamepad_update_test.cpp)
    target_compile_definitions(gamepad_update_test PRIVATE PVZ_NATIVE_REPLACEMENT_TEST=1)
    target_include_directories(gamepad_update_test PRIVATE src)
    add_test(NAME gamepad_repeat_body COMMAND gamepad_update_test)
    add_executable(xinput_seam_test tests/xinput_seam_test.cpp src/input/xinput_seam.cpp)
    target_compile_definitions(xinput_seam_test PRIVATE PVZ_XINPUT_SEAM_TEST=1)
    target_include_directories(xinput_seam_test PRIVATE src)
    target_link_libraries(xinput_seam_test PRIVATE rex::runtime)
    rexglue_apply_target_settings(xinput_seam_test)
    add_test(NAME xinput_seam COMMAND xinput_seam_test)
    add_executable(net_lockstep_test
        tests/net_lockstep_test.cpp
        src/net/udp_socket.cpp
        src/net/net_protocol.cpp
        src/net/net_transport.cpp
        src/net/state_hash.cpp
        src/net/lockstep_session.cpp
        src/net/lan_discovery.cpp
        src/net/nat_traversal.cpp)
    target_include_directories(net_lockstep_test PRIVATE src)
    if(WIN32)
        target_link_libraries(net_lockstep_test PRIVATE ws2_32)
    endif()
    add_test(NAME net_lockstep COMMAND net_lockstep_test)
    add_executable(net_steam_test
        tests/net_steam_test.cpp
        src/net/udp_socket.cpp
        src/net/net_protocol.cpp
        src/net/net_transport.cpp
        src/net/steam_loader.cpp
        src/net/steam_transport.cpp
        src/net/state_hash.cpp
        src/net/lockstep_session.cpp)
    target_include_directories(net_steam_test PRIVATE src)
    if(WIN32)
        target_link_libraries(net_steam_test PRIVATE ws2_32)
    elseif(UNIX AND NOT APPLE)
        target_link_libraries(net_steam_test PRIVATE ${CMAKE_DL_LIBS})
    endif()
    add_test(NAME net_steam COMMAND net_steam_test)
    add_executable(net_t38_test
        tests/net_t38_test.cpp
        src/net/net_transport.cpp
        src/net/udp_socket.cpp
        src/net/net_protocol.cpp
        src/net/lan_discovery.cpp
        src/net/nat_traversal.cpp)
    target_include_directories(net_t38_test PRIVATE src)
    if(WIN32)
        target_link_libraries(net_t38_test PRIVATE ws2_32)
    endif()
    add_test(NAME net_t38 COMMAND net_t38_test)
    add_executable(pvz-udp-relay tools/pvz_udp_relay.cpp)
    if(WIN32)
        target_link_libraries(pvz-udp-relay PRIVATE ws2_32)
    endif()
    if(Python3_Interpreter_FOUND)
        add_test(NAME net_resource_report COMMAND ${Python3_EXECUTABLE} -I -B
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/net_resource_test.py)
        add_test(NAME net_relay COMMAND ${Python3_EXECUTABLE} -I
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/net_relay_test.py $<TARGET_FILE:pvz-udp-relay>)
    endif()
    add_executable(state_dump_test src/state_dump.cpp)
    target_compile_definitions(state_dump_test PRIVATE PVZ_STATE_DUMP_TEST=1)
    target_include_directories(state_dump_test PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(state_dump_test PRIVATE rex::runtime)
    rexglue_apply_target_settings(state_dump_test)
    add_test(NAME state_dump_pool COMMAND state_dump_test)
    add_executable(pointer_mapping_test tests/pointer_mapping_test.cpp)
    target_include_directories(pointer_mapping_test PRIVATE src)
    add_test(NAME pointer_mapping COMMAND pointer_mapping_test)
    add_executable(input_activity_test tests/input_activity_test.cpp)
    target_include_directories(input_activity_test PRIVATE src)
    add_test(NAME input_activity COMMAND input_activity_test)

    add_executable(display_cadence_test tests/display_cadence_test.cpp)
    target_include_directories(display_cadence_test PRIVATE src)
    add_test(NAME display_cadence COMMAND display_cadence_test)
    add_executable(linux_desktop_test tests/linux_desktop_test.cpp src/linux_desktop.cpp)
    target_include_directories(linux_desktop_test PRIVATE src)
    target_link_libraries(linux_desktop_test PRIVATE rex::runtime)
    rexglue_apply_target_settings(linux_desktop_test)
    add_test(NAME linux_desktop COMMAND linux_desktop_test
        ${CMAKE_CURRENT_SOURCE_DIR}/metadata/icons/app.ico
        ${CMAKE_CURRENT_SOURCE_DIR}/metadata/icons/game.png)
    add_executable(local_players_test tests/local_players_test.cpp)
    target_include_directories(local_players_test PRIVATE src)
    add_test(NAME local_players COMMAND local_players_test)
    add_executable(mouse_prompt_test tests/mouse_prompt_test.cpp)
    target_include_directories(mouse_prompt_test PRIVATE src)
    add_test(NAME mouse_prompt COMMAND mouse_prompt_test)
    add_executable(bridge_mnk_test tests/bridge_mnk_test.cpp)
    target_include_directories(bridge_mnk_test PRIVATE src)
    target_link_libraries(bridge_mnk_test PRIVATE rex::runtime)
    rexglue_apply_target_settings(bridge_mnk_test)
    # Register the same bridge switch without linking gameplay hooks.
    target_sources(bridge_mnk_test PRIVATE tests/bridge_mnk_cvars.cpp src/key_bindings.cpp
        src/render_scale.cpp src/render/xenos_common.cpp)
    add_test(NAME bridge_mnk COMMAND bridge_mnk_test)
    add_executable(game_edition_test tests/game_edition_test.cpp src/game_edition.cpp)
    target_include_directories(game_edition_test PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(game_edition_test PRIVATE rex::runtime)
    if(WIN32)
        target_link_libraries(game_edition_test PRIVATE bcrypt)
    endif()
    rexglue_apply_target_settings(game_edition_test)
    add_test(NAME game_edition COMMAND game_edition_test ${CMAKE_CURRENT_SOURCE_DIR}/assets
        "${CMAKE_CURRENT_SOURCE_DIR}/Plants vs. Zombies (World) (XBLA)/584109FF/000D0000/281104A67F7C961E2736A5F6F524D43FC81EB79158"
        "${CMAKE_CURRENT_SOURCE_DIR}/Plants vs. Zombies (USA) (En,Ja,Fr,De,Es,It).iso")
endif()

pvz_keep_guest_barriers()
rexglue_setup_target(pvz GPU_PLUGINS xenos)
add_custom_command(TARGET pvz POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/config/pc_defaults.toml
        $<TARGET_FILE_DIR:pvz>/pc_defaults.toml)
if(UNIX AND NOT APPLE)
    # The executable's $ORIGIN RPATH expects the SDK runtime beside it.
    add_custom_command(TARGET pvz POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:rex::runtime> $<TARGET_FILE_DIR:pvz>)
endif()

add_executable(pvz_inspect EXCLUDE_FROM_ALL scripts/inspect_xex.cpp)
target_link_libraries(pvz_inspect PRIVATE rex::runtime)
rexglue_apply_target_settings(pvz_inspect)

if(BUILD_TESTING)
  add_executable(render_seam_player tools/render_seam_player.cpp)
  target_compile_features(render_seam_player PRIVATE cxx_std_23)
  if(MSVC)
    target_compile_options(render_seam_player PRIVATE /EHsc /O2)
  else()
    target_compile_options(render_seam_player PRIVATE -O2)
  endif()
  add_test(NAME render_seam_player_self_test COMMAND render_seam_player --self-test)
endif()
if(WIN32)
    add_custom_command(TARGET pvz_inspect POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:pvz_inspect> $<TARGET_FILE_DIR:pvz_inspect>
        COMMAND_EXPAND_LISTS)
endif()

# The packaged macOS SDK provides the loader and its matching MoltenVK manifest.
if(APPLE AND BUILD_TESTING AND TARGET rex::vulkan-loader)
    include(cmake/macos-check.cmake)
endif()
