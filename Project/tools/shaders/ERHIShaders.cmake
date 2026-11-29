
find_program(ERHI_SLANGC slangc HINTS "$ENV{ERHI_SLANG_DIR}/bin" DOC "Slang compiler")
find_program(ERHI_SPIRV_CROSS spirv-cross HINTS "$ENV{ERHI_SPIRV_CROSS_DIR}/bin" DOC "SPIRV-Cross")
set(_ERHI_SHADER_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/ShaderBuild.cmake" CACHE INTERNAL "")

function(erhi_add_shader target)
    cmake_parse_arguments(S "" "NAME;SOURCE" "STAGES" ${ARGN})
    if(NOT ERHI_SLANGC OR NOT ERHI_SPIRV_CROSS)
        message(FATAL_ERROR "erhi_add_shader: set ERHI_SLANGC and ERHI_SPIRV_CROSS "
                            "(or the ERHI_SLANG_DIR / ERHI_SPIRV_CROSS_DIR environment variables)")
    endif()
    get_filename_component(source "${S_SOURCE}" ABSOLUTE)
    set(outDir "${CMAKE_CURRENT_BINARY_DIR}/erhi_shaders")
    set(header "${outDir}/${S_NAME}.h")
    string(REPLACE ";" "," stages "${S_STAGES}")

    add_custom_command(
        OUTPUT "${header}"
        COMMAND "${CMAKE_COMMAND}"
            "-DSLANGC=${ERHI_SLANGC}"
            "-DSPIRV_CROSS=${ERHI_SPIRV_CROSS}"
            "-DSOURCE=${source}"
            "-DNAME=${S_NAME}"
            "-DSTAGES=${stages}"
            "-DOUT=${header}"
            "-DWORK=${outDir}/${S_NAME}.work"
            -P "${_ERHI_SHADER_SCRIPT}"
        DEPENDS "${source}" "${_ERHI_SHADER_SCRIPT}"
        COMMENT "ERHI shader ${S_NAME}"
        VERBATIM)
    target_sources(${target} PRIVATE "${header}")
    target_include_directories(${target} PRIVATE "${outDir}")
endfunction()
