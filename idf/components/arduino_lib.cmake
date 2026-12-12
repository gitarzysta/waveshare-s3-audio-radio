# Helps to register an Arduino library as an IDF component. The library source is cloned at a
# pinned tag into the component folder on the first build (it is not part of this repository).
# Sets lib_src (include folder) and lib_sources.
macro(arduino_library_fetch repo tag)
    set(lib_dir ${CMAKE_CURRENT_LIST_DIR}/${tag})
    if(NOT EXISTS ${lib_dir}/library.properties AND NOT CMAKE_BUILD_EARLY_EXPANSION)
        execute_process(
            COMMAND git -c advice.detachedHead=false clone --quiet --depth 1 --branch ${tag} ${repo} ${lib_dir}
            RESULT_VARIABLE res)
        if(res)
            message(FATAL_ERROR "Cannot clone ${repo} at ${tag}")
        endif()
    endif()
    if(EXISTS ${lib_dir}/src)
        set(lib_src ${lib_dir}/src)
    else()
        set(lib_src ${lib_dir})
    endif()
    file(GLOB_RECURSE lib_sources ${lib_src}/*.cpp ${lib_src}/*.c)
    list(FILTER lib_sources EXCLUDE REGEX "/examples/")
endmacro()
