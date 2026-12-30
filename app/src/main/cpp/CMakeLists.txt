cmake_minimum_required(VERSION 3.22.1)
project(ets1_android)

add_library(ets1 SHARED
    main.cpp
    renderer.cpp
    graphics_settings.cpp
)

find_library(log-lib log)
find_library(android-lib android)
find_library(gles-lib GLESv2)

target_link_libraries(ets1
    ${android-lib}
    ${log-lib}
    ${gles-lib}
)
