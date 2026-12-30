# RecompAchievements 493eca89f4951a6055008bcdba83e00ed39aeae5, desktop SDK only.
# Keep RetroAchievements disabled (no console memory rules for Xbox 360).
set(rc sdk/third_party/rcheevos)
file(GLOB runtime_sources "${rc}/src/runtime/*.c" "${rc}/src/util/*.c")
add_library(rl_achievements STATIC sdk/src/rl_achievements.c sdk/src/rl_ra.c
    sdk/third_party/cjson/cJSON.c ${runtime_sources})
target_compile_definitions(rl_achievements PRIVATE RC_DISABLE_LUA)
target_include_directories(rl_achievements PUBLIC sdk/include
    PRIVATE sdk/third_party/cjson ${rc}/include ${rc}/src)
if(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(rl_achievements PUBLIC Threads::Threads m)
endif()
