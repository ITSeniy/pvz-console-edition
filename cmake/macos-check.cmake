# Compile host code against the real SDK without depending on pvz_codegen.
add_library(macos_host_objects OBJECT EXCLUDE_FROM_ALL
    src/render/vulkan_backend.cpp src/deterministic_replay.cpp src/game_edition.cpp
    src/crt_compat.cpp src/recomplauncher.cpp)
target_include_directories(macos_host_objects PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(macos_host_objects PRIVATE rex::runtime)
rexglue_apply_target_settings(macos_host_objects)

add_executable(macos_vulkan_test tests/macos_vulkan_test.cpp)
target_link_libraries(macos_vulkan_test PRIVATE Vulkan::Headers rex::vulkan-loader)
add_test(NAME macos_vulkan COMMAND macos_vulkan_test)
set_tests_properties(macos_vulkan PROPERTIES
    SKIP_RETURN_CODE 77
    ENVIRONMENT "VK_DRIVER_FILES=${REXGLUE_MOLTENVK_ICD}")

add_test(NAME macos_steam_lobby COMMAND net_steam_test +connect_lobby 109775241001234567)

set(macos_tests achievement_catalog cheats native_render native_replacement typed_replacement portable_hash
    mouse_input widget_tree replay_event net_lockstep net_steam net_t38
    pointer_mapping input_activity local_players mouse_prompt macos_vulkan)
set_property(TEST ${macos_tests} macos_steam_lobby gamepad_repeat_body guest_barriers
    render_seam_player_self_test APPEND PROPERTY LABELS macos-host)
list(TRANSFORM macos_tests APPEND "_test" OUTPUT_VARIABLE macos_test_targets)
set(macos_check_dependencies macos_host_objects ${macos_test_targets} gamepad_update_test render_seam_player)
# The part of the check that an Intel Mac can do for Apple Silicon.
add_custom_target(macos-check-build DEPENDS ${macos_check_dependencies})
add_custom_target(macos-check
    COMMAND "${CMAKE_CTEST_COMMAND}" -L "^macos-host$" --no-tests=error --output-on-failure
    DEPENDS ${macos_check_dependencies}
    USES_TERMINAL VERBATIM)
