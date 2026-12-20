# Helps to register an Arduino library as an IDF component. The library source is cloned at a
# pinned tag into the component folder on the first build (it is not part of this repository),
# and the commit is compared with the pinned one, because a tag can be moved.
# Files patches/*.patch next to the component's CMakeLists.txt are applied to the clone in name
# order (fixes the pinned release does not have). A changed set of patches fetches the library
# again.
# Sets lib_src (include folder) and lib_sources.
macro(arduino_library_fetch repo tag commit)
    set(lib_dir ${CMAKE_CURRENT_LIST_DIR}/${tag})
    file(GLOB lib_patches ${CMAKE_CURRENT_LIST_DIR}/patches/*.patch)
    list(SORT lib_patches)
    set(lib_stamp "${commit}\n")
    foreach(patch ${lib_patches})
        file(SHA256 ${patch} patch_hash)
        get_filename_component(patch_name ${patch} NAME)
        string(APPEND lib_stamp "${patch_hash} ${patch_name}\n")
    endforeach()
    if(NOT CMAKE_BUILD_EARLY_EXPANSION)
        set(lib_have "")
        if(EXISTS ${lib_dir}/.fetched)
            file(READ ${lib_dir}/.fetched lib_have)
        endif()
        if(NOT lib_have STREQUAL lib_stamp)
            # Clone next to the target and rename at the end: an interrupted clone leaves no
            # half-filled folder that later builds would take for the library.
            file(REMOVE_RECURSE ${lib_dir} ${lib_dir}.partial)
            execute_process(
                COMMAND git -c advice.detachedHead=false clone --quiet --depth 1 --branch ${tag} ${repo} ${lib_dir}.partial
                RESULT_VARIABLE res)
            if(res)
                file(REMOVE_RECURSE ${lib_dir}.partial)
                message(FATAL_ERROR "Cannot clone ${repo} at ${tag}")
            endif()
            execute_process(COMMAND git -C ${lib_dir}.partial rev-parse HEAD
                OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE)
            if(NOT head STREQUAL "${commit}")
                file(REMOVE_RECURSE ${lib_dir}.partial)
                message(FATAL_ERROR "${repo} ${tag} is ${head}, expected ${commit}")
            endif()
            foreach(patch ${lib_patches})
                execute_process(COMMAND git -C ${lib_dir}.partial apply --ignore-whitespace ${patch} RESULT_VARIABLE res)
                if(res)
                    file(REMOVE_RECURSE ${lib_dir}.partial)
                    message(FATAL_ERROR "Cannot apply ${patch} to ${repo} ${tag}")
                endif()
            endforeach()
            file(RENAME ${lib_dir}.partial ${lib_dir})
            file(WRITE ${lib_dir}/.fetched "${lib_stamp}")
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
