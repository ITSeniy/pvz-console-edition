# Differences between an ARM64 target and x86-64.
set(pvz_target_processor "${CMAKE_SYSTEM_PROCESSOR}")
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    list(LENGTH CMAKE_OSX_ARCHITECTURES pvz_arch_count)
    if(pvz_arch_count GREATER 1)
        message(FATAL_ERROR "The SDK packages hold one architecture each. Build arm64 and x86_64 separately.")
    endif()
    set(pvz_target_processor "${CMAKE_OSX_ARCHITECTURES}")
    # The SDK's compile flags follow CMAKE_SYSTEM_PROCESSOR alone.
    if(pvz_target_processor STREQUAL "arm64" AND NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
        message(FATAL_ERROR "On an Intel Mac use PVZ_ARCH=arm64 ./build-macos.sh build, "
            "or -DCMAKE_TOOLCHAIN_FILE=cmake/macos-arm64-cross.cmake")
    endif()
endif()
if(pvz_target_processor MATCHES "^(arm64|aarch64|ARM64)$")
    set(PVZ_ARM64 ON)
else()
    set(PVZ_ARM64 OFF)
endif()

# Clang joins a*b+c into one rounding step on ARM64. The x86 builds round twice,
# and a network game needs the same result on both sides. Generated code asks
# for the console's fused operations by name, so it keeps them.
if(PVZ_ARM64 AND NOT MSVC)
    add_compile_options(-ffp-contract=off)
endif()

# Replace the generated sources with copies that keep the guest's barriers.
# Call after the last set_source_files_properties() on generated files and
# before rexglue_setup_target().
macro(pvz_keep_guest_barriers)
    if(PVZ_ARM64 AND REXGLUE_ENTRYPOINT_GENERATED_SOURCES)
        set(pvz_ordered_sources)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/arm64-generated")
        foreach(pvz_source IN LISTS REXGLUE_ENTRYPOINT_GENERATED_SOURCES)
            get_filename_component(pvz_name "${pvz_source}" NAME)
            set(pvz_ordered "${CMAKE_CURRENT_BINARY_DIR}/arm64-generated/${pvz_name}")
            add_custom_command(OUTPUT "${pvz_ordered}"
                COMMAND "${CMAKE_COMMAND}" "-Dinput=${pvz_source}" "-Doutput=${pvz_ordered}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/guest-barriers.cmake"
                DEPENDS "${pvz_source}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/guest-barriers.cmake"
                VERBATIM)
            foreach(pvz_property COMPILE_OPTIONS COMPILE_DEFINITIONS)
                get_source_file_property(pvz_value "${pvz_source}" ${pvz_property})
                if(pvz_value)
                    set_source_files_properties("${pvz_ordered}" PROPERTIES ${pvz_property} "${pvz_value}")
                endif()
            endforeach()
            list(APPEND pvz_ordered_sources "${pvz_ordered}")
        endforeach()
        set(REXGLUE_ENTRYPOINT_GENERATED_SOURCES ${pvz_ordered_sources})
    endif()
endmacro()
