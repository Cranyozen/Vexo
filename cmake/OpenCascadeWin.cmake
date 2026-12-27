#****************************************************************************
#* Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
#* Modifications Copyright (c) 2026, Cranyozen
#* SPDX-License-Identifier: BSD-2-Clause
#****************************************************************************

set(OpenCASCADE_DIR CACHE PATH "Path where is located OpenCASCADE env.bat file")

# OpenCASCADE_DIR may actually points to opencascade/cmake
if(NOT EXISTS ${OpenCASCADE_DIR}/env.bat)
    cmake_path(GET OpenCASCADE_DIR PARENT_PATH OpenCASCADE_DIR_PARENT_PATH)
    if(EXISTS ${OpenCASCADE_DIR_PARENT_PATH}/env.bat)
        set(OpenCASCADE_DIR ${OpenCASCADE_DIR_PARENT_PATH})
    endif()
endif()

# Generate file "OpenCascadeWin_env.cmake"
if(EXISTS "${OpenCASCADE_DIR}/env.bat")
    execute_process(
        COMMAND cmd /c ${PROJECT_SOURCE_DIR}/scripts/gen-cmake-opencascade-vars.bat "${OpenCASCADE_DIR}"
        OUTPUT_FILE ${CMAKE_BINARY_DIR}/OpenCascadeWin_env.cmake
    )
    include(${CMAKE_BINARY_DIR}/OpenCascadeWin_env.cmake)
endif()

# Set OpenCASCADE variables
if(OpenCASCADE_FOUND)
    # Set variables for OpenCASCADE version
    file(READ ${OpenCASCADE_INCLUDE_DIR}/Standard_Version.hxx OpenCascade_FileVersionHxx)
    string(REGEX MATCH "define[ \t]+OCC_VERSION_MAJOR[ \t]+([0-9]+)" OpenCASCADE_MAJOR_VERSION "${OpenCascade_FileVersionHxx}")
    set(OpenCASCADE_MAJOR_VERSION ${CMAKE_MATCH_1})
    string(REGEX MATCH "define[ \t]+OCC_VERSION_MINOR[ \t]+([0-9]+)" OpenCASCADE_MINOR_VERSION "${OpenCascade_FileVersionHxx}")
    set(OpenCASCADE_MINOR_VERSION ${CMAKE_MATCH_1})
    string(REGEX MATCH "define[ \t]+OCC_VERSION_MAINTENANCE[ \t]+([0-9]+)" OpenCASCADE_MAINTENANCE_VERSION "${OpenCascade_FileVersionHxx}")
    set(OpenCASCADE_MAINTENANCE_VERSION ${CMAKE_MATCH_1})
    set(OpenCASCADE_VERSION "${OpenCASCADE_MAJOR_VERSION}.${OpenCASCADE_MINOR_VERSION}.${OpenCASCADE_MAINTENANCE_VERSION}")

    # Add OpenCASCADE "HAVE_RAPIDJSON" compile flags
    if(OpenCASCADE_HAVE_RAPIDJSON STREQUAL "true")
        list(APPEND Vexo_CompileDefinitions HAVE_RAPIDJSON)
    else()
        file(GLOB OpenCASCADE_CompileDefsCMakeFiles ${OpenCASCADE_DIR}/cmake/OpenCASCADECompileDefinitions*.cmake)
        foreach(CMakeFile ${OpenCASCADE_CompileDefsCMakeFiles})
            file(READ "${CMakeFile}" CMakeFileContents)
            if(CMakeFileContents MATCHES ":HAVE_RAPIDJSON>")
                list(APPEND Vexo_CompileDefinitions HAVE_RAPIDJSON)
                break()
            endif()
        endforeach()
    endif()

    set(OpenCASCADE_3RDPARTY_BINARY_DIRS
        ${TCL_DIR} ${TK_DIR} ${FREETYPE_DIR} ${FREEIMAGE_DIR} ${FFMPEG_DIR}
        ${TBB_DIR} ${OPENVR_DIR} ${JEMALLOC_DIR})
    list(REMOVE_DUPLICATES OpenCASCADE_3RDPARTY_BINARY_DIRS)

    set(OpenCASCADE_TOOLKITS ${Vexo_OcctCoreLibraries} ${Vexo_OcctIOLibraries})
    if(Vexo_CompactOCCT)
        # One static archive lets the linker discard unused toolkit code.
        add_library(VexoOCCT STATIC IMPORTED)
        set_target_properties(VexoOCCT PROPERTIES IMPORTED_LOCATION "${Vexo_CompactOCCT}")
        target_link_libraries(VexoOCCT INTERFACE "${Vexo_FreeTypeLibrary}"
            windowscodecs winmm ws2_32 psapi ole32 oleaut32 shell32 advapi32 gdi32 user32 opengl32)
        list(APPEND Vexo_CompileDefinitions OCCT_STATIC_BUILD HAVE_RAPIDJSON)
        foreach(OccTK IN LISTS OpenCASCADE_TOOLKITS)
            add_library(${OccTK} ALIAS VexoOCCT)
        endforeach()
        return()
    endif()

    foreach(OccTK ${OpenCASCADE_TOOLKITS})
        add_library(${OccTK} SHARED IMPORTED)
        set_target_properties(
            ${OccTK} PROPERTIES
            IMPORTED_IMPLIB "${OpenCASCADE_LIBRARY_DIR}/${OccTK}.lib"
            IMPORTED_LOCATION "${OpenCASCADE_BINARY_DIR}/${OccTK}.dll"
        )
    endforeach()

    # List all 3rd-party DLLs required by OpenCASCADE
    set(OpenCASCADE_3RDPARTY_DLLS)
    foreach(OccBINDIR ${OpenCASCADE_3RDPARTY_BINARY_DIRS})
        file(GLOB OccBINDIR_DLLS ${OccBINDIR}/*.dll)
        list(APPEND OpenCASCADE_3RDPARTY_DLLS ${OccBINDIR_DLLS})
    endforeach()
else()
    message(WARNING "OpenCASCADE not found from this location OpenCASCADE_DIR='${OpenCASCADE_DIR}' ")
endif()
