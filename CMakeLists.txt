#****************************************************************************
#* Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
#* SPDX-License-Identifier: BSD-2-Clause
#****************************************************************************

cmake_minimum_required(VERSION 3.16)

set(Vexo_VersionMajor 0)
set(Vexo_VersionMinor 0)
set(Vexo_VersionPatch 1)
set(Vexo_Version ${Vexo_VersionMajor}.${Vexo_VersionMinor}.${Vexo_VersionPatch})

project(
    Vexo
    VERSION ${Vexo_Version}
    DESCRIPTION "Vexo - Open-source 3D CAD viewer and converter"
    LANGUAGES CXX
)

option(Vexo_OptimizeSize "Optimize Release binaries for distribution size" ON)
if(Vexo_OptimizeSize)
    if(MSVC)
        string(REPLACE "/O2" "" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
        add_compile_options("$<$<CONFIG:Release>:/O1;/Gy;/Gw>")
        add_link_options("$<$<CONFIG:Release>:/OPT:REF;/OPT:ICF;/INCREMENTAL:NO>")
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        add_compile_options("$<$<CONFIG:Release>:-Os;-ffunction-sections;-fdata-sections>")
        if(APPLE)
            add_link_options("$<$<CONFIG:Release>:-Wl,-dead_strip>")
        elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            add_link_options("$<$<CONFIG:Release>:-Wl,--gc-sections;-Wl,--as-needed>")
        endif()
    endif()
    include(CheckIPOSupported)
    check_ipo_supported(RESULT Vexo_IPOSupported LANGUAGES CXX)
    if(Vexo_IPOSupported)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    endif()
endif()

# Ninja matches /showIncludes byte for byte. CMake can decode localized
# compiler output using the Windows ANSI code page even on a UTF-8 console.
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja" AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(probe_dir "${CMAKE_BINARY_DIR}/CMakeFiles/vexo-includes")
    file(MAKE_DIRECTORY "${probe_dir}")
    file(WRITE "${probe_dir}/probe.h" "")
    file(WRITE "${probe_dir}/probe.cpp" "#include \"probe.h\"\n")
    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" /nologo /showIncludes /Zs probe.cpp
        WORKING_DIRECTORY "${probe_dir}"
        OUTPUT_VARIABLE includes ERROR_VARIABLE includes ENCODING NONE
        RESULT_VARIABLE probe_result
    )
    if(NOT probe_result EQUAL 0 OR NOT includes MATCHES "([^\r\n]+: +)[A-Za-z]:[/\\\\][^\r\n]*probe[.]h")
        message(FATAL_ERROR "Cannot determine MSVC /showIncludes prefix: ${includes}")
    endif()
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "${CMAKE_MATCH_1}")
endif()

set(Vexo_CompanyName "Fougue SAS")
set(Vexo_Copyright "Copyright (c) 2016, ${Vexo_CompanyName}")
set(VexoApp_Description  ${PROJECT_DESCRIPTION})
set(VexoConv_Description "VexoConv - Open-source 3D CAD converter(CLI)")

set(CMAKE_EXECUTE_PROCESS_COMMAND_ECHO STDOUT)

# Find git commit hash and revision number
set(Vexo_VersionCommit 0)
set(Vexo_VersionRevNum 0)

find_package(Git)
if(Git_FOUND)
    # Maybe use preferrably add_custom_command() with PRE_BUILD event?
    message(STATUS "GIT_EXECUTABLE=${GIT_EXECUTABLE}")
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        OUTPUT_VARIABLE Vexo_VersionCommit
    )
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-list --count HEAD
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        OUTPUT_VARIABLE Vexo_VersionRevNum
    )
    # Fix newline character at the end of Vexo_VersionCommit and Vexo_VersionRevNum variables
    string(REGEX REPLACE "\n$" "" Vexo_VersionCommit "${Vexo_VersionCommit}")
    string(REGEX REPLACE "\n$" "" Vexo_VersionRevNum "${Vexo_VersionRevNum}")
    # execute_process() may have failed, so make sure Vexo_Version[Commit/RevNum] are not empty strings
    # Note: execute_process() could fail in the typical case where Vexo source code was extracted
    #       from ZIP archive file(ie not via "git clone")
    if(Vexo_VersionCommit STREQUAL "")
        set(Vexo_VersionCommit 0)
    endif()
    if(Vexo_VersionRevNum STREQUAL "")
        set(Vexo_VersionRevNum 0)
    endif()
endif()

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

# Find bit size of the target machine
math(EXPR Vexo_TargetArchBitSize "8 * ${CMAKE_SIZEOF_VOID_P}")

##########
# Options
##########

option(Vexo_BuildTests "Build Vexo testing suite" OFF)
option(Vexo_BuildPluginAssimp "Build plugin to import/export mesh files supported by Assimp" OFF)
if(WIN32)
    set(Vexo_PostBuildCopyRuntimeDLLs_DefaultValue OFF)
    if(CMAKE_GENERATOR MATCHES "Visual Studio")
        set(Vexo_PostBuildCopyRuntimeDLLs_DefaultValue ON)
    endif()

    message(STATUS "Vexo_PostBuildCopyRuntimeDLLs_DefaultValue=${Vexo_PostBuildCopyRuntimeDLLs_DefaultValue}")
    option(
        Vexo_PostBuildCopyRuntimeDLLs
        "\
Add post build step to copy all runtime DLLs alongside Vexo executable.\n\
This simplifies running Vexo from eg Visual Studio IDE\
"
        ${Vexo_PostBuildCopyRuntimeDLLs_DefaultValue}
    )
endif()

option(Vexo_BuildApp "Build Vexo GUI application" ON)
option(Vexo_Benchmark "Enable single-file load and rotation benchmark in the GUI" OFF)
option(Vexo_BuildConvCli "Build Vexo CLI converter" ON)

if(MSVC)
    option(Vexo_EnablePch "Enable precompiled headers" OFF)
    mark_as_advanced(Vexo_EnablePch)
    message(STATUS "Vexo_EnablePch=${Vexo_EnablePch}")
endif()

# TODO
# option(Vexo_BuildPluginGmio "Build plugin to import/export mesh files supported by gmio" OFF)

##########
# Qt
##########

find_package(QT NAMES Qt6 Qt5 REQUIRED)
if(QT_FOUND)
    message(STATUS "Qt version ${QT_VERSION}")
    if(QT_VERSION VERSION_LESS 5.12)
        message(FATAL_ERROR "Qt >= 5.12 is required but detected version is ${QT_VERSION}")
    endif()

    set("Qt${QT_VERSION_MAJOR}_DIR" "${QT_DIR}")

    if(Vexo_BuildApp OR Vexo_BuildConvCli)
        find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)
    endif()

    if(Vexo_BuildApp)
        find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Gui Widgets Test)
        if(WIN32 AND QT_VERSION_MAJOR EQUAL 5)
            find_package(Qt5 REQUIRED COMPONENTS WinExtras)
        elseif(QT_VERSION_MAJOR EQUAL 6)
            find_package(Qt6 REQUIRED COMPONENTS OpenGLWidgets)
            get_target_property(_qt_core_type Qt6::Core TYPE)
            if(WIN32 AND _qt_core_type STREQUAL "STATIC_LIBRARY")
                set(Vexo_StaticQt6 ON)
            endif()
        endif()

        if(Vexo_PostBuildCopyRuntimeDLLs OR Vexo_StaticQt6)
            find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Svg)
        endif()
    endif()
endif()

# Qt 6.8.3's FindWrapOpenGL adds AGL even when the macOS SDK no longer ships it.
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND TARGET WrapOpenGL::WrapOpenGL)
    get_target_property(_gl_links WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
    list(FILTER _gl_links EXCLUDE REGEX "^(-framework AGL|.*/AGL[.]framework(/.*)?)$")
    set_property(TARGET WrapOpenGL::WrapOpenGL PROPERTY INTERFACE_LINK_LIBRARIES "${_gl_links}")
endif()

#qt_standard_project_setup()
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTORCC OFF)

##########
# Compiler config
##########

set(CMAKE_CXX_STANDARD 17)

set(
    Vexo_CompileDefinitions
    QT_DISABLE_DEPRECATED_BEFORE=0x050F00
    QT_IMPLICIT_QFILEINFO_CONSTRUCTION
)
set(Vexo_CompileOptions)

if(MSVC)
    list(APPEND Vexo_CompileDefinitions NOMINMAX)
    # Deletion of pointer to incomplete type 'XXXX'; no destructor called
    list(APPEND Vexo_CompileOptions /we4150)
    # Specify both the source character set and the execution character set as UTF-8
    list(APPEND Vexo_CompileOptions /utf-8)
    # Enables multi-processing for compiling source files
    list(APPEND Vexo_CompileOptions /MP)
    if(QT_VERSION_MAJOR EQUAL 6)
        list(APPEND Vexo_CompileDefinitions _USE_MATH_DEFINES)
    endif()
elseif(APPLE)
    list(APPEND Vexo_CompileDefinitions GL_SILENCE_DEPRECATION)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    list(
        APPEND Vexo_CompileOptions
        -Wno-undefined-var-template
        -Wno-deprecated-declarations
        -Wno-macro-redefined
    )
endif()

if(Vexo_TargetArchBitSize STREQUAL "32")
    if(APPLE)
        list(APPEND Vexo_CompileDefinitions _DARWIN_USE_64_BIT_INODE)
    elseif(UNIX)
        list(APPEND Vexo_CompileDefinitions _FILE_OFFSET_BITS=64  _LARGEFILE64_SOURCE=1)
    endif()

    if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm")
        # See:
        #     https://stackoverflow.com/questions/48149323/what-does-the-gcc-warning-project-parameter-passing-for-x-changed-in-gcc-7-1-m
        #     https://stackoverflow.com/questions/52020305/what-exactly-does-gccs-wpsabi-option-do-what-are-the-implications-of-supressi
        list(APPEND Vexo_CompileOptions -Wno-psabi)
    endif()
endif()

##########
# Linker config
##########

set(VexoCore_LinkDirectories)
set(VexoCore_LinkLibraries)
set(VexoIO_LinkLibraries)

find_package(Threads REQUIRED)
list(APPEND VexoCore_LinkLibraries Threads::Threads)

if(MSVC)
    list(APPEND VexoCore_LinkLibraries Opengl32 User32)
elseif(APPLE)
    list(APPEND VexoCore_LinkLibraries iconv)
elseif(HAIKU)
    list(APPEND VexoCore_LinkLibraries iconv)
endif()

##########
# Set "include" directories
##########

set(
    Vexo_IncludeDirectories
    src/3rdparty
    ${CMAKE_BINARY_DIR}
)

##########
# VexoCore+VexoIO source files
##########

file(
    GLOB VexoCore_SourceFiles
    ${PROJECT_SOURCE_DIR}/src/base/*.cpp
    ${PROJECT_SOURCE_DIR}/src/graphics/*.cpp
    ${PROJECT_SOURCE_DIR}/src/gui/*.cpp
    ${PROJECT_SOURCE_DIR}/src/3rdparty/fmt/src/format.cc
)

file(
    GLOB VexoIO_SourceFiles
    ${PROJECT_SOURCE_DIR}/src/io_dxf/*.cpp
    ${PROJECT_SOURCE_DIR}/src/io_image/*.cpp
    ${PROJECT_SOURCE_DIR}/src/io_occ/*.cpp
    ${PROJECT_SOURCE_DIR}/src/io_off/*.cpp
    ${PROJECT_SOURCE_DIR}/src/io_sldprt/*.cpp
    ${PROJECT_SOURCE_DIR}/src/io_ply/*.cpp
    ${PROJECT_SOURCE_DIR}/src/3rdparty/miniply/miniply.cpp
)

##########
# VexoCore+VexoIO header files
##########

file(
    GLOB VexoCore_HeaderFiles
    ${PROJECT_SOURCE_DIR}/src/base/*.h
    ${PROJECT_SOURCE_DIR}/src/graphics/*.h
    ${PROJECT_SOURCE_DIR}/src/gui/*.h
)

file(
    GLOB VexoIO_HeaderFiles
    ${PROJECT_SOURCE_DIR}/src/io_dxf/*.h
    ${PROJECT_SOURCE_DIR}/src/io_image/*.h
    ${PROJECT_SOURCE_DIR}/src/io_occ/*.h
    ${PROJECT_SOURCE_DIR}/src/io_off/*.h
    ${PROJECT_SOURCE_DIR}/src/io_sldprt/*.h
    ${PROJECT_SOURCE_DIR}/src/io_ply/*.h
)


##########
# OpenCascade
##########

if(WIN32)
    # Can't use find_package(OpenCASCADE) as OpenCASCADEConfig.cmake is broken for Windows platform
    # See https://dev.opencascade.org/content/3rdparty-hard-coded-paths-when-building-against-opencascade
    include(${PROJECT_SOURCE_DIR}/cmake/OpenCascadeWin.cmake)
    if (OpenCASCADE_FOUND)
        # Add OpenCASCADE include directory
        if(OpenCASCADE_VERSION VERSION_LESS 7.5.0)
            list(APPEND Vexo_IncludeDirectories ${PROJECT_SOURCE_DIR}/src/3rdparty/occt/patch_pre7.5)
        endif()

        list(APPEND Vexo_IncludeDirectories ${OpenCASCADE_INCLUDE_DIR})

        # Add OpenCASCADE library directories
        # Note: QtCreator option "Run->Add build library search to PATH" will add to PATH env variable
        #       the contents of VexoCore_LinkDirectories variable. For convenience, let's add also the
        #       directories containing DLLs
        list(
            APPEND VexoCore_LinkDirectories
            ${OpenCASCADE_BINARY_DIR}
            ${OpenCASCADE_LIBRARY_DIR}
            ${OpenCASCADE_3RDPARTY_BINARY_DIRS}
        )    
     endif()
else()
    find_package(OpenCASCADE REQUIRED)
    if(OpenCASCADE_FOUND)
        # It seems that OpenCascade cmake package files specify INTERFACE_INCLUDE_DIRECTORIES
        # starting from 7.7.0 version only
        # Older versions require to explicitly add OpenCascade include dir
        get_target_property(OpenCASCADE_TKernel_INCLUDE_DIR TKernel INTERFACE_INCLUDE_DIRECTORIES)
        list(FIND OpenCASCADE_TKernel_INCLUDE_DIR ${OpenCASCADE_INCLUDE_DIR} OpenCASCADE_TKernel_INCLUDE_DIR_IsSet)
        if(OpenCASCADE_TKernel_INCLUDE_DIR_IsSet EQUAL -1)
            list(APPEND Vexo_IncludeDirectories ${OpenCASCADE_INCLUDE_DIR})
        endif()
    endif()
endif()

list(APPEND Vexo_CompileDefinitions OCCT_HANDLE_NOCAST)
if(UNIX AND NOT APPLE)
    list(APPEND Vexo_CompileDefinitions OCC_CONVERT_SIGNALS)
endif()

if(OpenCASCADE_FOUND)
    message(STATUS "OpenCascade version ${OpenCASCADE_VERSION}")

    # std::iterator class template(used as a base class to provide typedefs) is deprecated in C++17
    # OpenCascade < 7.7.0 uses std::iterator for NCollection_StlIterator and this is causing many
    # deprecation warnings
    if(OpenCASCADE_VERSION VERSION_LESS 7.7.0)
        if(MSVC)
            # Silent warnings C4996 and STL4015
            list(APPEND Vexo_CompileDefinitions _SILENCE_CXX17_ITERATOR_BASE_CLASS_DEPRECATION_WARNING)
        elseif((CMAKE_CXX_COMPILER_ID MATCHES "GNU") AND (CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 12))
            list(APPEND Vexo_CompileOptions -Wno-deprecated-declarations)
        endif()
    endif()

    # Add OpenCASCADE libraries
    list(
        APPEND VexoCore_LinkLibraries
        # FoundationClasses
        TKernel TKMath
        # ModelingData
        TKG2d TKG3d TKGeomBase TKBRep
        # ModelingAlgorithms
        TKBO TKBool TKGeomAlgo TKHLR TKMesh TKPrim TKShHealing TKTopAlgo
        # Visualization
        TKMeshVS TKOpenGl TKService TKV3d
        # ApplicationFramework
        TKBin TKBinL TKBinXCAF TKCAF TKCDF TKLCAF TKVCAF TKXml TKXmlL
        # DataExchange
        TKXCAF TKXmlXCAF TKXSBase
    )

    if(OpenCASCADE_VERSION VERSION_GREATER_EQUAL 7.8.0)
        list(APPEND VexoIO_LinkLibraries TKDE)
        list(APPEND VexoIO_LinkLibraries TKDEIGES)
        list(APPEND VexoIO_LinkLibraries TKDESTEP)
        list(APPEND VexoIO_LinkLibraries TKDESTL)
        list(APPEND VexoIO_LinkLibraries TKDEVRML)
    else()
        list(APPEND VexoIO_LinkLibraries TKIGES TKXDEIGES)
        list(APPEND VexoIO_LinkLibraries TKSTEP TKSTEP209 TKSTEPAttr TKSTEPBase TKXDESTEP)
        list(APPEND VexoIO_LinkLibraries TKSTL)
        list(APPEND VexoIO_LinkLibraries TKVRML)
        if(OpenCASCADE_VERSION VERSION_GREATER_EQUAL 7.7.0)
            list(APPEND VexoIO_LinkLibraries TKXDE)
        endif()
    endif()

    # OBJ/glTF support
    if(OpenCASCADE_VERSION VERSION_GREATER_EQUAL 7.4.0)
        list(APPEND VexoIO_LinkLibraries TKRWMesh)
        if(OpenCASCADE_VERSION VERSION_GREATER_EQUAL 7.8.0)
            list(APPEND VexoIO_LinkLibraries TKDEOBJ TKDEGLTF)
        endif()
    else()
        list(
            REMOVE_ITEM VexoIO_SourceFiles
            ${PROJECT_SOURCE_DIR}/src/io_occ/io_occ_base_mesh.cpp
            ${PROJECT_SOURCE_DIR}/src/io_occ/io_occ_gltf_reader.cpp
            ${PROJECT_SOURCE_DIR}/src/io_occ/io_occ_obj_reader.cpp
        )
        message(STATUS "glTF reader disabled because OpenCascade < v7.4")
        message(STATUS "OBJ reader disabled because OpenCascade < v7.4")
    endif()

    if(OpenCASCADE_VERSION VERSION_LESS 7.5.0)
        list(REMOVE_ITEM VexoIO_SourceFiles ${PROJECT_SOURCE_DIR}/src/io_occ/io_occ_gltf_writer.cpp)
        message(STATUS "glTF writer disabled because OpenCascade < v7.5")
    endif()

    if(OpenCASCADE_VERSION VERSION_LESS 7.6.0)
        list(REMOVE_ITEM VexoIO_SourceFiles ${PROJECT_SOURCE_DIR}/src/io_occ/io_occ_obj_writer.cpp)
        message(STATUS "OBJ writer disabled because OpenCascade < v7.6")
    endif()

    # VRML support
    if(OpenCASCADE_VERSION VERSION_LESS 7.7.0)
        list(REMOVE_ITEM VexoIO_SourceFiles ${PROJECT_SOURCE_DIR}/src/io_occ/io_occ_vrml_reader.cpp)
        message(STATUS "VRML reader disabled because OpenCascade < v7.7")
    endif()
endif()

##########
# Assimp plugin
##########

if(Vexo_BuildPluginAssimp)
    if(OpenCASCADE_VERSION VERSION_GREATER_EQUAL 7.5.0)
        find_package(assimp)
        if(NOT assimp_FOUND)
            message(WARNING "Assimp library not found")
        endif()
    else()
        message(STATUS "Assimp reader disabled because OpenCascade < v7.5")
    endif()
endif()

if(assimp_FOUND)
    message(STATUS "assimp version ${assimp_VERSION}")
    set(VEXO_HAVE_ASSIMP 1)

    file(GLOB VexoPluginAssimp_HeaderFiles ${PROJECT_SOURCE_DIR}/src/io_assimp/*.h)
    file(GLOB VexoPluginAssimp_SourceFiles ${PROJECT_SOURCE_DIR}/src/io_assimp/*.cpp)
    list(APPEND VexoIO_HeaderFiles ${VexoPluginAssimp_HeaderFiles})
    list(APPEND VexoIO_SourceFiles ${VexoPluginAssimp_SourceFiles})

    list(APPEND VexoIO_LinkLibraries ${ASSIMP_LIBRARIES})

    list(GET ASSIMP_INCLUDE_DIRS 0 assimp_IncludeDir)
    file(READ "${assimp_IncludeDir}/assimp/version.h" assimp_FileVersionH)
    if(assimp_FileVersionH MATCHES "aiGetVersionPatch")
        set(VEXO_HAVE_ASSIMP_aiGetVersionPatch 1)
    else()
        message(STATUS "Assimp function aiGetVersionPatch() not available")
    endif()
endif()

##########
# gmio
##########

# TODO Finalize
if(gmio_FOUND)
    message(STATUS "gmio version ${gmio_VERSION}")
    set(VEXO_HAVE_GMIO 1)

    file(GLOB VexoPluginGmio_HeaderFiles ${PROJECT_SOURCE_DIR}/src/io_gmio/*.h)
    file(GLOB VexoPluginGmio_SourceFiles ${PROJECT_SOURCE_DIR}/src/io_gmio/*.cpp)
    list(APPEND VexoIO_HeaderFiles ${VexoPluginGmio_HeaderFiles})
    list(APPEND VexoIO_SourceFiles ${VexoPluginGmio_SourceFiles})

    # Needs -L$$GMIO_ROOT/lib -lgmio_static -lzlibstatic
    list(APPEND VexoIO_LinkLibraries ${GMIO_LIBRARIES})
endif()

##########
# Configure files
##########

configure_file(${PROJECT_SOURCE_DIR}/cmake/vexo_config.h.in  common/vexo_config.h  @ONLY)
configure_file(${PROJECT_SOURCE_DIR}/cmake/vexo_version.h.in common/vexo_version.h @ONLY)
if(WIN32)
    configure_file(${PROJECT_SOURCE_DIR}/cmake/version_VexoApp.rc.in  version_VexoApp.rc  @ONLY)
    configure_file(${PROJECT_SOURCE_DIR}/cmake/version_VexoConv.rc.in version_VexoConv.rc @ONLY)
endif()

##########
# Icons for Vexo exe targets
##########

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(Vexo_AppIconMacOS images/appicon.icns)
    set_source_files_properties(images/appicon.icns PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
endif()

if(MSVC)
    set(Vexo_RcIconsWin ${PROJECT_SOURCE_DIR}/images/appicon.rc)
endif()

##########
# Target: VexoCore(static lib)
##########

add_library(VexoCore STATIC ${VexoCore_HeaderFiles} ${VexoCore_SourceFiles})

target_include_directories(VexoCore PRIVATE ${Vexo_IncludeDirectories})
target_compile_definitions(VexoCore PRIVATE ${Vexo_CompileDefinitions})
target_compile_options(VexoCore PRIVATE ${Vexo_CompileOptions})
target_link_libraries(VexoCore PRIVATE ${VexoCore_LinkLibraries})

add_library(VexoCoreLib INTERFACE)
target_link_libraries(VexoCoreLib INTERFACE VexoCore ${VexoCore_LinkLibraries})
target_link_directories(VexoCoreLib INTERFACE ${VexoCore_LinkDirectories})
target_include_directories(VexoCoreLib INTERFACE ${Vexo_IncludeDirectories})

if(Vexo_EnablePch)
    target_precompile_headers(VexoCore PRIVATE "${PROJECT_SOURCE_DIR}/cmake/pch_VexoCore.h")
endif()

##########
# Target: VexoIO(static lib)
##########

add_library(VexoIO STATIC ${VexoIO_HeaderFiles} ${VexoIO_SourceFiles})

target_include_directories(VexoIO PRIVATE ${Vexo_IncludeDirectories})
target_compile_definitions(VexoIO PRIVATE ${Vexo_CompileDefinitions})
target_compile_options(VexoIO PRIVATE ${Vexo_CompileOptions})
target_link_libraries(VexoIO PRIVATE VexoCore ${VexoIO_LinkLibraries})
if(TARGET Qt${QT_VERSION_MAJOR}::Core)
    target_link_libraries(VexoIO PRIVATE Qt${QT_VERSION_MAJOR}::Core)
    target_compile_definitions(VexoIO PRIVATE VEXO_SW_XML)
endif()

# Probe private ZIP headers and exported symbols, which vary between Qt packages.
if(assimp_FOUND)
    if(QT_VERSION_MAJOR EQUAL 6 AND QT_VERSION VERSION_GREATER_EQUAL 6.10)
        find_package(Qt6CorePrivate QUIET)
        find_package(Qt6GuiPrivate QUIET)
    endif()
    include(CheckCXXSourceCompiles)
    include(CMakePushCheckState)
    set(_zip_target "")
    foreach(_module Gui Core)
        set(_candidate Qt${QT_VERSION_MAJOR}::${_module}Private)
        if(NOT TARGET ${_candidate})
            continue()
        endif()
        cmake_push_check_state(RESET)
        set(CMAKE_REQUIRED_LIBRARIES ${_candidate})
        set(CMAKE_REQUIRED_INCLUDES "${PROJECT_SOURCE_DIR}/src/bambu")
        check_cxx_source_compiles([=[
            #include "zip_headers.h"
            int main() {
                QZipReader reader(QStringLiteral("input"));
                QZipWriter writer(QStringLiteral("output"));
                writer.setCompressionPolicy(QZipWriter::NeverCompress);
                writer.close();
                return reader.fileInfoList().size();
            }
        ]=] VEXO_ZIP_QT${QT_VERSION_MAJOR}_${_module})
        cmake_pop_check_state()
        if(VEXO_ZIP_QT${QT_VERSION_MAJOR}_${_module})
            set(_zip_target ${_candidate})
            break()
        endif()
    endforeach()
    if(_zip_target)
        message(STATUS "Bambu 3MF and ZPAC support: ${_zip_target}")
        add_library(BambuArchive STATIC src/bambu/bambu.cpp src/bambu/zpac.cpp)
        target_link_libraries(BambuArchive PRIVATE ${_zip_target})
        target_compile_definitions(VexoIO PRIVATE VEXO_BAMBU_ARCHIVE)
        target_link_libraries(VexoIO PRIVATE BambuArchive)
    else()
        message(WARNING "Qt private ZIP API unavailable. Using standard Assimp 3MF import only.")
    endif()
endif()
add_library(VexoIOLib INTERFACE)
target_link_libraries(VexoIOLib INTERFACE VexoIO VexoCoreLib ${VexoIO_LinkLibraries})

if(Vexo_EnablePch)
    target_precompile_headers(VexoIO PRIVATE "${PROJECT_SOURCE_DIR}/cmake/pch_VexoCore.h")
endif()

##########
# Target: VexoApp
##########

set(VexoApp_HeaderFiles)
set(VexoApp_SourceFiles)
set(VexoApp_LinkLibraries)

# VexoApp headers + sources
file(
    GLOB VexoApp_HeaderFiles
    ${PROJECT_SOURCE_DIR}/src/app/*.h
    ${PROJECT_SOURCE_DIR}/src/measure/*.h
    ${PROJECT_SOURCE_DIR}/src/qtbackend/*.h
    ${PROJECT_SOURCE_DIR}/src/qtcommon/*.h
)

file(
    GLOB VexoApp_SourceFiles
    ${PROJECT_SOURCE_DIR}/src/app/*.cpp
    ${PROJECT_SOURCE_DIR}/src/measure/*.cpp
    ${PROJECT_SOURCE_DIR}/src/qtbackend/*.cpp
    ${PROJECT_SOURCE_DIR}/src/qtcommon/*.cpp
)

if(NOT (WIN32 AND QT_VERSION_MAJOR EQUAL 5))
    list(FILTER VexoApp_HeaderFiles EXCLUDE REGEX "win_taskbar.*\\.h$")
    list(FILTER VexoApp_SourceFiles EXCLUDE REGEX "win_taskbar.*\\.cpp$")
endif()

if(WIN32)
    list(APPEND VexoApp_SourceFiles ${CMAKE_BINARY_DIR}/version_VexoApp.rc)
endif()

# VexoApp UI files
file(GLOB VexoApp_QtUiFiles ${PROJECT_SOURCE_DIR}/src/app/*.ui)

# VexoApp libs
list(
    APPEND VexoApp_LinkLibraries
    VexoCoreLib
    VexoIOLib
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
)

if(WIN32 AND QT_VERSION_MAJOR EQUAL 5)
    list(APPEND VexoApp_LinkLibraries Qt5::WinExtras)
elseif(QT_VERSION_MAJOR EQUAL 6)
    list(APPEND VexoApp_LinkLibraries Qt6::OpenGLWidgets)
endif()

if(Vexo_PostBuildCopyRuntimeDLLs OR Vexo_StaticQt6)
    list(APPEND VexoApp_LinkLibraries Qt${QT_VERSION_MAJOR}::Svg)
endif()

option(Vexo_PrivateRuntime "Load Windows x64 dependencies from runtime" OFF)
if(MSVC AND Vexo_PrivateRuntime)
    set(Vexo_RuntimeResources runtime_config/runtime.qrc)

endif()

if(Vexo_BuildApp)
    add_executable(
        vexo
        ${VexoApp_SourceFiles}
        ${VexoApp_HeaderFiles}
        ${VexoApp_QtUiFiles}
        i18n/vexo.qrc
        ${Vexo_RuntimeResources}
        i18n/qt${QT_VERSION_MAJOR}base.qrc
        images/vexo.qrc
        src/cli/main.cpp
        src/cli/cli_export.cpp
        src/cli/console.cpp
        ${Vexo_RcIconsWin}
        ${Vexo_AppIconMacOS}
    )

    set_property(SOURCE src/cli/main.cpp APPEND PROPERTY COMPILE_DEFINITIONS
        "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,vexo>:VEXO_EMBEDDED_RENDERER>")

    if(MSVC AND Vexo_PrivateRuntime)
        target_sources(vexo PRIVATE cmake/vexo-runtime.manifest)
    endif()
    target_compile_definitions(vexo PRIVATE ${Vexo_CompileDefinitions})
    if(Vexo_Benchmark)
        target_compile_definitions(vexo PRIVATE VEXO_BENCHMARK)
    endif()
    target_compile_options(vexo PRIVATE ${Vexo_CompileOptions})
    target_link_libraries(vexo PRIVATE ${VexoApp_LinkLibraries})
    if(Vexo_StaticQt6)
        qt6_import_plugins(vexo
            INCLUDE_BY_TYPE platforms Qt6::QWindowsIntegrationPlugin
            INCLUDE_BY_TYPE iconengines Qt6::QSvgIconPlugin
            INCLUDE_BY_TYPE imageformats Qt6::QSvgPlugin)
    endif()
    if(APPLE)
        target_link_libraries(vexo PRIVATE "-framework CoreServices")
        set(model_extensions step stp iges igs brep rle occ stl dxf off ply)
        if(OpenCASCADE_VERSION VERSION_GREATER_EQUAL 7.4)
            list(APPEND model_extensions gltf glb obj)
        endif()
        if(OpenCASCADE_VERSION VERSION_GREATER_EQUAL 7.7)
            list(APPEND model_extensions wrl wrz vrml)
        endif()
        if(VEXO_HAVE_ASSIMP)
            list(APPEND model_extensions amf 3ds 3mf dae zae fbx x3d x3dv x3db x3dz x3dbz x3dvz
                 blend blender blend1 blend2 x)
        endif()
        # Preserve CMake's bundle metadata and advertise Vexo as an alternate viewer.
        list(JOIN model_extensions "</string><string>" model_extensions_xml)
        file(READ "${CMAKE_ROOT}/Modules/MacOSXBundleInfo.plist.in" bundle_template)
        string(REPLACE "<dict>" "<dict>
    <key>CFBundleDocumentTypes</key>
    <array><dict>
        <key>CFBundleTypeName</key><string>3D Model</string>
        <key>CFBundleTypeRole</key><string>Viewer</string>
        <key>LSHandlerRank</key><string>Alternate</string>
        <key>CFBundleTypeExtensions</key><array><string>${model_extensions_xml}</string></array>
    </dict></array>" bundle_template "${bundle_template}")
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/VexoInfo.plist.in" "${bundle_template}")
        set_property(TARGET vexo PROPERTY MACOSX_BUNDLE_INFO_PLIST
                     "${CMAKE_CURRENT_BINARY_DIR}/VexoInfo.plist.in")
    endif()
    if(WIN32)
        target_link_libraries(vexo PRIVATE bcrypt)
    endif()
    # Required by generated Qt UI files
    target_include_directories(vexo PRIVATE ${PROJECT_SOURCE_DIR}/src/app)

    if(Vexo_EnablePch)
        target_precompile_headers(vexo PRIVATE "${PROJECT_SOURCE_DIR}/cmake/pch_VexoApp.h")
    endif()

    set_target_properties(
        vexo
        PROPERTIES
            OUTPUT_NAME vexo
            MACOSX_BUNDLE_BUNDLE_NAME "Vexo"
            MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
            MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
            MACOSX_BUNDLE_COPYRIGHT ${Vexo_Copyright}
            MACOSX_BUNDLE_ICON_FILE appicon.icns
            MACOSX_BUNDLE_GUI_IDENTIFIER "pro.fougue.vexo"  # See QTBUG-135882
            MACOSX_BUNDLE TRUE
            WIN32_EXECUTABLE TRUE
            AUTOMOC ON  AUTOUIC ON  AUTORCC ON
    )

    if(Vexo_PostBuildCopyRuntimeDLLs)
        # Run "qmake -query QT_INSTALL_PLUGINS" to retrieve base folder of Qt plugins
        get_target_property(Qt_QMAKE_EXECUTABLE Qt${QT_VERSION_MAJOR}::qmake IMPORTED_LOCATION)
        execute_process(
            COMMAND ${Qt_QMAKE_EXECUTABLE} -query QT_INSTALL_PLUGINS
            OUTPUT_VARIABLE QtPluginsDir
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )

        # Copy required Qt plugins
        file(GLOB QtPluginIconEnginesDLLs  "${QtPluginsDir}/iconengines/qsvgicon*.dll")
        file(GLOB QtPluginImageFormatsDLLs "${QtPluginsDir}/imageformats/qsvg*.dll")
        file(GLOB QtPluginPlatformsDLLs    "${QtPluginsDir}/platforms/qwindows*.dll")
        set(QtPluginsDLLs ${QtPluginIconEnginesDLLs} ${QtPluginImageFormatsDLLs} ${QtPluginPlatformsDLLs})
        foreach(QtPluginDLL ${QtPluginsDLLs})
            cmake_path(GET QtPluginDLL PARENT_PATH QtPluginDLL_Path)
            cmake_path(GET QtPluginDLL_Path FILENAME QtPluginDLL_PathName)
            add_custom_command(
                TARGET vexo POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:vexo>/plugins/${QtPluginDLL_PathName}"
            )
            add_custom_command(
                TARGET vexo POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${QtPluginDLL}" "$<TARGET_FILE_DIR:vexo>/plugins/${QtPluginDLL_PathName}"
            )
        endforeach()

        # Copy OpenCascade 3rd-party DLLs
        foreach(Occ3rdDLL ${OpenCASCADE_3RDPARTY_DLLS})
            add_custom_command(
                TARGET vexo POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "${Occ3rdDLL}" $<TARGET_FILE_DIR:vexo>
            )
        endforeach()

        # Copy runtime DLLs specified with library IMPORTED_LOCATION property
        add_custom_command(
            TARGET vexo POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_RUNTIME_DLLS:vexo> $<TARGET_FILE_DIR:vexo>
            COMMAND_EXPAND_LISTS
        )
    endif() # Vexo_PostBuildCopyRuntimeDLLs
endif() # Vexo_BuildApp

##########
# Target: vexo-conv
##########

file(
    GLOB VexoConv_HeaderFiles
    ${PROJECT_SOURCE_DIR}/src/cli/*.h
    ${PROJECT_SOURCE_DIR}/src/qtbackend/*.h
    ${PROJECT_SOURCE_DIR}/src/qtcommon/*.h
)
list(
    APPEND VexoConv_HeaderFiles
    ${PROJECT_SOURCE_DIR}/src/app/app_module_properties.h
    ${PROJECT_SOURCE_DIR}/src/app/app_module.h
    ${PROJECT_SOURCE_DIR}/src/app/app_ui_state.h
    ${PROJECT_SOURCE_DIR}/src/app/library_info.h
    ${PROJECT_SOURCE_DIR}/src/app/recent_files.h
)

file(
    GLOB VexoConv_SourceFiles
    ${PROJECT_SOURCE_DIR}/src/cli/*.cpp
    ${PROJECT_SOURCE_DIR}/src/qtbackend/*.cpp
    ${PROJECT_SOURCE_DIR}/src/qtcommon/*.cpp
)
list(
    APPEND VexoConv_SourceFiles
    ${PROJECT_SOURCE_DIR}/src/app/app_module_properties.cpp
    ${PROJECT_SOURCE_DIR}/src/app/app_module.cpp
    ${PROJECT_SOURCE_DIR}/src/app/app_ui_state.cpp
    ${PROJECT_SOURCE_DIR}/src/app/recent_files.cpp
)
if(WIN32)
    list(APPEND VexoConv_SourceFiles ${CMAKE_BINARY_DIR}/version_VexoConv.rc)
endif()

if(Vexo_BuildConvCli)
    add_executable(
        vexo-conv
        ${VexoConv_HeaderFiles}
        ${VexoConv_SourceFiles}
        i18n/vexo.qrc
        ${Vexo_RuntimeResources}
        i18n/qt${QT_VERSION_MAJOR}base.qrc
        ${Vexo_RcIconsWin}
        ${Vexo_AppIconMacOS}
    )

    target_compile_definitions(vexo-conv PRIVATE ${Vexo_CompileDefinitions})
    target_link_libraries(vexo-conv PRIVATE Qt${QT_VERSION_MAJOR}::Gui)
    target_compile_options(vexo-conv PRIVATE ${Vexo_CompileOptions})
    target_link_libraries(
        vexo-conv PRIVATE
        VexoCoreLib
        VexoIOLib
        Qt${QT_VERSION_MAJOR}::Core
    )

    if(Vexo_EnablePch)
        target_precompile_headers(vexo-conv PRIVATE "${PROJECT_SOURCE_DIR}/cmake/pch_VexoCore.h")
    endif()

    set_target_properties(
        vexo-conv PROPERTIES
            OUTPUT_NAME vexo-conv
            WIN32_EXECUTABLE FALSE
            AUTORCC ON
    )
endif() # Vexo_BuildConvCli

##########
# Target: test-vexo
##########

if(Vexo_BuildTests)
    enable_testing()

    file(GLOB VexoTests_HeaderFiles ${PROJECT_SOURCE_DIR}/tests/*.h)
    file(GLOB VexoTests_SourceFiles ${PROJECT_SOURCE_DIR}/tests/*.cpp)
    add_executable(
        test-vexo
        ${VexoTests_HeaderFiles}
        ${VexoTests_SourceFiles}
        # src/measure
        ${PROJECT_SOURCE_DIR}/src/measure/measure_display.cpp
        ${PROJECT_SOURCE_DIR}/src/measure/measure_tool.cpp
        ${PROJECT_SOURCE_DIR}/src/measure/measure_tool_brep.cpp
        # src/app
        ${PROJECT_SOURCE_DIR}/src/app/app_module.cpp
        ${PROJECT_SOURCE_DIR}/src/app/app_module_properties.cpp
        ${PROJECT_SOURCE_DIR}/src/app/app_ui_state.cpp
        ${PROJECT_SOURCE_DIR}/src/app/document_files_watcher.cpp
        ${PROJECT_SOURCE_DIR}/src/app/qstring_utils.cpp
        ${PROJECT_SOURCE_DIR}/src/app/qtgui_utils.cpp
        ${PROJECT_SOURCE_DIR}/src/app/recent_files.cpp
        ${PROJECT_SOURCE_DIR}/src/app/recent_thumbnail_refresher.cpp
        ${PROJECT_SOURCE_DIR}/src/app/theme.cpp
        ${PROJECT_SOURCE_DIR}/images/vexo.qrc
        # src/qtcommon
        ${PROJECT_SOURCE_DIR}/src/qtcommon/qtcore_utils.cpp
        ${PROJECT_SOURCE_DIR}/src/qtbackend/qsettings_storage.cpp
    )

    target_compile_definitions(test-vexo PRIVATE ${Vexo_CompileDefinitions})
    target_compile_options(test-vexo PRIVATE ${Vexo_CompileOptions})
    target_link_libraries(
        test-vexo PRIVATE
        VexoCoreLib
        VexoIOLib
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Test
    )

    set_target_properties(
        test-vexo PROPERTIES
            WIN32_EXECUTABLE FALSE
            AUTOMOC ON
            AUTORCC ON
    )

    file(GLOB VexoTests_InputFiles ${PROJECT_SOURCE_DIR}/tests/inputs/*.*)
    file(COPY ${VexoTests_InputFiles} DESTINATION ${CMAKE_BINARY_DIR}/tests/inputs)
    file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/tests/outputs)

    add_test(NAME test-vexo COMMAND test-vexo)
endif()

##########
# Target: OtherFiles
##########

add_custom_target(
    OtherFiles SOURCES
    .github/CI_OVERVIEW.md
    .github/sonar/project.properties
    .github/workflows/ci_desktop.yml
    .github/workflows/ci_windows.yml
    .github/workflows/sonar.yml
    images/credits.txt
    scripts/bump-version.rb
    scripts/gen-cmake-opencascade-vars.bat
    cmake/vexo_config.h.in
    cmake/vexo_version.h.in
    LICENSE.txt
    README.md
)

##########
# Custom steps to be processed, if file ".../cmake/CustomSteps.cmake" exists
##########

if (EXISTS "${PROJECT_SOURCE_DIR}/cmake/CustomSteps.cmake")
    message(STATUS "File '${PROJECT_SOURCE_DIR}/cmake/CustomSteps.cmake' found...")
    include(${PROJECT_SOURCE_DIR}/cmake/CustomSteps.cmake)
endif()
