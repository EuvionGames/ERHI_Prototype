function(erhi_module name)
    cmake_parse_arguments(M "" "" "SOURCES;PUBLIC_DEPS;PRIVATE_DEPS" ${ARGN})

    add_library(ERHI_${name} STATIC ${M_SOURCES})
    add_library(ERHI::${name} ALIAS ERHI_${name})
    set_target_properties(ERHI_${name} PROPERTIES
        EXPORT_NAME ${name}
        DEBUG_POSTFIX d)
    target_include_directories(ERHI_${name} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_compile_features(ERHI_${name} PUBLIC cxx_std_20)
    target_link_libraries(ERHI_${name}
        PUBLIC ${M_PUBLIC_DEPS}
        PRIVATE ${M_PRIVATE_DEPS})

    if(MSVC)
        target_compile_options(ERHI_${name} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(ERHI_${name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()
