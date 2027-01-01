cmake_minimum_required(VERSION 3.22.1)
project(ets1_android)

add_library(app-glue STATIC
    ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c
)
target_include_directories(app-glue PUBLIC
    ${ANDROID_NDK}/sources/android/native_app_glue
)

add_library(ets1 SHARED
    main.cpp
    audio_player.cpp
    renderer.cpp
    font_renderer.cpp
    graphics_settings.cpp
    scs_archive.cpp
    scs_model.cpp truck_interior.cpp
    scs_material.cpp
    scs_asset_catalog.cpp
    dds_texture.cpp
    dds_decode.cpp
    dds_asset_loader.cpp
    gl_texture.cpp
    storage_paths.cpp
    session_controller.cpp
    profile_store.cpp
    frame_stats.cpp
    png_asset_texture.cpp
)
target_include_directories(ets1 PRIVATE
    ${ANDROID_NDK}/sources/android/native_app_glue
)
find_library(log-lib log)
find_library(android-lib android)
find_library(gles-lib GLESv2)
find_library(egl-lib EGL)
find_library(z-lib z)
target_link_libraries(ets1
    app-glue ${android-lib} ${log-lib} ${gles-lib} ${egl-lib} ${z-lib}
)
