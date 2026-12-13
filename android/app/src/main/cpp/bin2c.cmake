# Generates a C++ header containing uint32_t SPIR-V arrays from compiled .spv files.
# Expected args: -DSPIRV_DIR=<dir> -DOUTPUT=<header_path>

set(SHADERS
    "lit3d.vert:kSpvLit3DVert"
    "unlit3d.vert:kSpvUnlit3DVert"
    "color3d.frag:kSpvColor3DFrag"
    "sprite2d.vert:kSpvSprite2DVert"
    "sprite2d.frag:kSpvSprite2DFrag"
)

file(WRITE "${OUTPUT}" "#pragma once\n#include <cstdint>\n#include <cstddef>\n\nnamespace axolotl {\n\n")

foreach(ENTRY ${SHADERS})
    string(REPLACE ":" ";" PARTS "${ENTRY}")
    list(GET PARTS 0 FNAME)
    list(GET PARTS 1 SYM)
    set(SPV_PATH "${SPIRV_DIR}/${FNAME}.spv")
    if(NOT EXISTS "${SPV_PATH}")
        message(FATAL_ERROR "Missing compiled SPIR-V file: ${SPV_PATH}")
    endif()

    file(READ "${SPV_PATH}" HEX_DATA HEX)
    string(LENGTH "${HEX_DATA}" HEX_LEN)
    math(EXPR WORD_COUNT "${HEX_LEN} / 8")

    file(APPEND "${OUTPUT}" "static const uint32_t ${SYM}[] = {\n")
    set(POS 0)
    set(LINE_ACC "    ")
    set(WORDS_ON_LINE 0)
    while(POS LESS HEX_LEN)
        string(SUBSTRING "${HEX_DATA}" ${POS} 2 B0)
        math(EXPR P1 "${POS} + 2")
        string(SUBSTRING "${HEX_DATA}" ${P1} 2 B1)
        math(EXPR P2 "${POS} + 4")
        string(SUBSTRING "${HEX_DATA}" ${P2} 2 B2)
        math(EXPR P3 "${POS} + 6")
        string(SUBSTRING "${HEX_DATA}" ${P3} 2 B3)
        string(APPEND LINE_ACC "0x${B3}${B2}${B1}${B0}u, ")
        math(EXPR WORDS_ON_LINE "${WORDS_ON_LINE} + 1")
        if(WORDS_ON_LINE EQUAL 8)
            file(APPEND "${OUTPUT}" "${LINE_ACC}\n")
            set(LINE_ACC "    ")
            set(WORDS_ON_LINE 0)
        endif()
        math(EXPR POS "${POS} + 8")
    endwhile()
    if(WORDS_ON_LINE GREATER 0)
        file(APPEND "${OUTPUT}" "${LINE_ACC}\n")
    endif()
    file(APPEND "${OUTPUT}" "};\nstatic const size_t ${SYM}Size = sizeof(${SYM});\n\n")
endforeach()

file(APPEND "${OUTPUT}" "}  // namespace axolotl\n")
