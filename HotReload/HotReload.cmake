# hot_reload_bundle (<juce plugin target> <product name> <version> [folder name for the user's cores])
#
# Adds target <plugin>_Bundle: a .vst3 folder with the shell as the binary the DAW loads and the JUCE-built VST3 next to
# it as core-<version>.dll. Ship that folder instead of the one JUCE makes, and the core file alone for hot updates.
set(HOT_RELOAD_DIR ${CMAKE_CURRENT_LIST_DIR})
function(hot_reload_bundle target product version)
    get_target_property(arch_dir ${target}_VST3 LIBRARY_OUTPUT_DIRECTORY)
    get_filename_component(arch "${arch_dir}" NAME)
    if(NOT arch MATCHES "-")
        if(WIN32)
            set(arch x86_64-win)
        else()
            set(arch ${CMAKE_SYSTEM_PROCESSOR}-linux)
        endif()
    endif()
    if(WIN32)
        set(shell_suffix .vst3)
        set(core_suffix .dll)
    else()
        set(shell_suffix .so)
        set(core_suffix .so)
    endif()
    set(root ${CMAKE_BINARY_DIR}/bundle)
    set(bundle "${root}/${product}.vst3")

    add_library(${target}_Shell MODULE ${HOT_RELOAD_DIR}/Shell.cpp)
    target_compile_definitions(${target}_Shell PRIVATE HR_APP_NAME="${product}")
    target_include_directories(${target}_Shell PRIVATE $<TARGET_PROPERTY:juce_vst3_headers,INTERFACE_INCLUDE_DIRECTORIES>)
    set_target_properties(${target}_Shell PROPERTIES PREFIX "" OUTPUT_NAME "${product}" SUFFIX ${shell_suffix}
        CXX_VISIBILITY_PRESET hidden MSVC_RUNTIME_LIBRARY "MultiThreaded")
    if(MSVC)
        target_compile_options(${target}_Shell PRIVATE /EHsc /utf-8)
    else()
        target_link_libraries(${target}_Shell PRIVATE ${CMAKE_DL_LIBS})
    endif()

    add_custom_target(${target}_Bundle ALL
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${bundle}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${bundle}/Contents/${arch}"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:${target}_Shell>" "${bundle}/Contents/${arch}/${product}${shell_suffix}"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:${target}_VST3>" "${bundle}/Contents/${arch}/core-${version}${core_suffix}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${root}/core"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:${target}_VST3>" "${root}/core/core-${version}${core_suffix}"
        VERBATIM)
    add_dependencies(${target}_Bundle ${target}_Shell ${target}_VST3)
endfunction()
