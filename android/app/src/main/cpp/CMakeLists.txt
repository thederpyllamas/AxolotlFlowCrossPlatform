cmake_minimum_required(VERSION 3.22.1)
project(axolotl_core LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AXOLOTL_USE_VULKAN "Build native renderer with Vulkan backend (Android 10+)" OFF)

get_filename_component(SHARED_CPP_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../../shared/cpp" ABSOLUTE)

set(COMMON_SRCS
    "${SHARED_CPP_DIR}/engine/LevelLoader.cpp"
    "${SHARED_CPP_DIR}/engine/GameSimulation.cpp"
    "${SHARED_CPP_DIR}/gfx/PngLoader.cpp"
    "${SHARED_CPP_DIR}/gfx/AxolotlMeshBuilder.cpp"
    "${SHARED_CPP_DIR}/audio/PcmAudioMixer.cpp"
    "${SHARED_CPP_DIR}/app/AxolotlApp.cpp"
    AndroidBridge.cpp
)

if(AXOLOTL_USE_VULKAN)
    file(GLOB GLSLC_CANDIDATES
        "${ANDROID_NDK}/shader-tools/*/glslc"
        "${ANDROID_NDK}/shader-tools/*/glslc.exe"
    )
    list(GET GLSLC_CANDIDATES 0 GLSLC_EXEC)
    if(NOT GLSLC_EXEC)
        find_program(GLSLC_EXEC glslc)
    endif()
    if(NOT GLSLC_EXEC)
        message(FATAL_ERROR "glslc not found in NDK (${ANDROID_NDK}/shader-tools/*) or PATH")
    endif()

    set(SHADER_SRC_DIR "${SHARED_CPP_DIR}/gfx/shaders")
    set(SPV_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/spv")
    set(GEN_HEADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(GEN_SPV_HEADER "${GEN_HEADER_DIR}/VulkanSpirvShaders.hpp")
    file(MAKE_DIRECTORY "${SPV_OUT_DIR}" "${GEN_HEADER_DIR}")

    set(SHADER_FILES
        lit3d.vert
        unlit3d.vert
        color3d.frag
        sprite2d.vert
        sprite2d.frag
    )
    set(SPV_OUTPUTS "")
    foreach(SH_FILE IN LISTS SHADER_FILES)
        set(SH_IN "${SHADER_SRC_DIR}/${SH_FILE}")
        set(SH_OUT "${SPV_OUT_DIR}/${SH_FILE}.spv")
        add_custom_command(
            OUTPUT "${SH_OUT}"
            COMMAND "${GLSLC_EXEC}" --target-env=vulkan1.1 -O "${SH_IN}" -o "${SH_OUT}"
            DEPENDS "${SH_IN}"
            COMMENT "Compiling Vulkan shader ${SH_FILE} -> SPIR-V"
            VERBATIM
        )
        list(APPEND SPV_OUTPUTS "${SH_OUT}")
    endforeach()

    add_custom_command(
        OUTPUT "${GEN_SPV_HEADER}"
        COMMAND "${CMAKE_COMMAND}"
            "-DSPIRV_DIR=${SPV_OUT_DIR}"
            "-DOUTPUT=${GEN_SPV_HEADER}"
            -P "${CMAKE_CURRENT_LIST_DIR}/bin2c.cmake"
        DEPENDS ${SPV_OUTPUTS} "${CMAKE_CURRENT_LIST_DIR}/bin2c.cmake"
        COMMENT "Embedding Vulkan SPIR-V binaries into VulkanSpirvShaders.hpp"
        VERBATIM
    )

    add_library(axolotl_core SHARED
        ${COMMON_SRCS}
        "${SHARED_CPP_DIR}/gfx/VulkanContext.cpp"
        "${SHARED_CPP_DIR}/gfx/VulkanRenderer3D.cpp"
        "${SHARED_CPP_DIR}/gfx/VulkanSpriteBatch2D.cpp"
        "${GEN_SPV_HEADER}"
    )

    target_include_directories(axolotl_core PRIVATE
        "${SHARED_CPP_DIR}"
        "${GEN_HEADER_DIR}"
    )
    target_compile_definitions(axolotl_core PRIVATE AXOLOTL_GFX_VULKAN=1)
else()
    add_library(axolotl_core SHARED
        ${COMMON_SRCS}
        "${SHARED_CPP_DIR}/gfx/SpriteBatch2D.cpp"
        "${SHARED_CPP_DIR}/gfx/Renderer3D.cpp"
    )

    target_include_directories(axolotl_core PRIVATE
        "${SHARED_CPP_DIR}"
    )
endif()

target_compile_options(axolotl_core PRIVATE
    -O3
    -Wall
    -Wextra
    -fvisibility=hidden
)

find_library(log-lib log)
find_library(android-lib android)

if(AXOLOTL_USE_VULKAN)
    find_library(vulkan-lib vulkan)
    target_link_libraries(axolotl_core ${log-lib} ${android-lib} ${vulkan-lib})
else()
    find_library(gles2-lib GLESv2)
    target_link_libraries(axolotl_core ${log-lib} ${android-lib} ${gles2-lib})
endif()
