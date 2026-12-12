cmake_minimum_required(VERSION 3.22.1)
project(axolotl_core LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(SHARED_CPP_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../../shared/cpp" ABSOLUTE)

add_library(axolotl_core SHARED
    "${SHARED_CPP_DIR}/engine/LevelLoader.cpp"
    "${SHARED_CPP_DIR}/engine/GameSimulation.cpp"
    "${SHARED_CPP_DIR}/gfx/PngLoader.cpp"
    "${SHARED_CPP_DIR}/gfx/SpriteBatch2D.cpp"
    "${SHARED_CPP_DIR}/gfx/AxolotlMeshBuilder.cpp"
    "${SHARED_CPP_DIR}/gfx/Renderer3D.cpp"
    "${SHARED_CPP_DIR}/audio/PcmAudioMixer.cpp"
    "${SHARED_CPP_DIR}/app/AxolotlApp.cpp"
    AndroidBridge.cpp
)

target_include_directories(axolotl_core PRIVATE
    "${SHARED_CPP_DIR}"
)

target_compile_options(axolotl_core PRIVATE
    -O3
    -Wall
    -Wextra
    -fvisibility=hidden
)

find_library(log-lib log)
find_library(android-lib android)
find_library(gles2-lib GLESv2)
target_link_libraries(axolotl_core ${log-lib} ${android-lib} ${gles2-lib})
