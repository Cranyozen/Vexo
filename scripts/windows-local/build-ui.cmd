@echo off
setlocal
cd /d "%~dp0..\.."
if not exist build-ui mkdir build-ui
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
set "PATH=C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
cmake -S . -B build-ui -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="%CD%/deps/5.15.2/msvc2019_64;%CD%/deps/assimp-6.0.5" -DOpenCASCADE_FOUND=ON -DOpenCASCADE_DIR="%CD%/deps/occt" -DOpenCASCADE_INCLUDE_DIR:PATH="%CD%/deps/inc" -DOpenCASCADE_LIBRARY_DIR:PATH="%CD%/deps/lib" -DOpenCASCADE_BINARY_DIR:PATH="%CD%/dist/runtime" -DVexo_PrivateRuntime=ON -DVexo_EnablePch=ON -DVexo_PostBuildCopyRuntimeDLLs=OFF -DVexo_BuildPluginAssimp=ON -DVexo_BuildConvCli=OFF > build-ui\configure.log 2>&1
if errorlevel 1 exit /b 1
rem Objects built with a broken /showIncludes prefix stay stale after reconfiguration.
set "build_flags=%~1"
if exist build-ui\.ninja_deps (
    ninja -C build-ui -t deps CMakeFiles/vexo.dir/src/app/widget_occ_view_controller.cpp.obj | findstr /C:"#deps 0," >nul
    if not errorlevel 1 set "build_flags=--clean-first"
)
cmake --build build-ui %build_flags% -j 10 > build-ui\compile.log 2>&1
