cmake_minimum_required(VERSION 3.22.1)
project(ccandroid C)

set(CMAKE_C_STANDARD 11)

# The portable core lives at the repo root, shared with any other frontend.
set(CC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../")
set(CORE_SRC "${CC_ROOT}/core/src")
set(TESS_DIR "${CC_ROOT}/core/third_party/libtess2")
set(STB_DIR  "${CC_ROOT}/core/third_party/stb")

file(GLOB CORE_SOURCES "${CORE_SRC}/*.c")
file(GLOB TESS_SOURCES "${TESS_DIR}/Source/*.c")

add_library(ccandroid SHARED
    cc_android.c
    game.c
    gl_draw.c
    touch_assets.c
    touch_overlay.c
    audio_android.c
    ${CORE_SOURCES}
    ${TESS_SOURCES}
)

target_include_directories(ccandroid PRIVATE
    ${CORE_SRC}
    "${TESS_DIR}/Include"
    ${STB_DIR}
)

target_compile_definitions(ccandroid PRIVATE CC_ANDROID=1)
target_compile_options(ccandroid PRIVATE -Wno-unused-parameter -Wno-sign-compare -Wno-unused-variable)

# z: the SWF loader inflates zlib-compressed tags (uncompress).
target_link_libraries(ccandroid android log z m GLESv3)
