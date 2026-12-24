# The embedded Xbox tile is also the project's source artwork for the Dock.
set(iconset "${CMAKE_CURRENT_BINARY_DIR}/PvZ.iconset")
file(MAKE_DIRECTORY "${iconset}")
foreach(size 16 32 128 256 512)
    foreach(scale 1 2)
        math(EXPR pixels "${size} * ${scale}")
        set(suffix "")
        if(scale EQUAL 2)
            set(suffix "@2x")
        endif()
        execute_process(COMMAND /usr/bin/sips -z ${pixels} ${pixels} "${input}"
            --out "${iconset}/icon_${size}x${size}${suffix}.png"
            OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
endforeach()
execute_process(COMMAND /usr/bin/iconutil -c icns -o "${output}" "${iconset}"
    COMMAND_ERROR_IS_FATAL ANY)
