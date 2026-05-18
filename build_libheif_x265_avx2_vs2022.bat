@echo off
setlocal EnableExtensions EnableDelayedExpansion

rem ============================================================
rem build_libheif_x265_avx2_vs2022_ascii.bat
rem
rem Run this script from:
rem   x64 Native Tools Command Prompt for VS 2022
rem
rem Required:
rem   CMake
rem   NASM in PATH
rem ============================================================

set "ROOT=G:\VisualStudioProjects\ImageToHeicConverterGUI"
set "X265_SRC=%ROOT%\extern\x265\source"
set "HEIF_SRC=%ROOT%\extern\libheif"
set "BUILD_DIR=%ROOT%\build"
set "THIRD=%ROOT%\thirdparty"

set "X265_BUILD=%BUILD_DIR%\x265"
set "HEIF_BUILD=%BUILD_DIR%\libheif"

echo.
echo === Check tools ===

where cmake >nul 2>nul
if errorlevel 1 (
    echo ERROR: cmake not found in PATH.
    exit /b 1
)

where cl >nul 2>nul
if errorlevel 1 (
    echo ERROR: cl.exe not found.
    echo Run this script from x64 Native Tools Command Prompt for VS 2022.
    exit /b 1
)

where dumpbin >nul 2>nul
if errorlevel 1 (
    echo ERROR: dumpbin.exe not found.
    echo Run this script from x64 Native Tools Command Prompt for VS 2022.
    exit /b 1
)

where nasm >nul 2>nul
if errorlevel 1 (
    echo ERROR: nasm.exe not found.
    echo Install NASM and add it to PATH. x265 AVX2 needs NASM assembly.
    exit /b 1
)

for /f "delims=" %%N in ('where nasm') do (
    set "NASM_EXE=%%N"
    goto nasm_found
)

:nasm_found
echo NASM=%NASM_EXE%
nasm -v

echo.
echo === Check source directories ===

if not exist "%X265_SRC%\CMakeLists.txt" (
    echo ERROR: x265 source CMakeLists.txt not found:
    echo %X265_SRC%\CMakeLists.txt
    exit /b 1
)

if not exist "%HEIF_SRC%\CMakeLists.txt" (
    echo ERROR: libheif source CMakeLists.txt not found:
    echo %HEIF_SRC%\CMakeLists.txt
    exit /b 1
)

echo.
echo === Clean old build output ===

if exist "%X265_BUILD%" rmdir /s /q "%X265_BUILD%"
if exist "%HEIF_BUILD%" rmdir /s /q "%HEIF_BUILD%"
if exist "%THIRD%" rmdir /s /q "%THIRD%"

mkdir "%BUILD_DIR%" 2>nul
mkdir "%THIRD%\include" 2>nul
mkdir "%THIRD%\include\libheif" 2>nul
mkdir "%THIRD%\lib" 2>nul
mkdir "%THIRD%\bin" 2>nul

echo.
echo === Configure x265 static library with NASM assembly ON ===

cmake -S "%X265_SRC%" -B "%X265_BUILD%" -G "Visual Studio 17 2022" -A x64 -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DCMAKE_C_FLAGS="/utf-8" -DCMAKE_CXX_FLAGS="/utf-8" -DCMAKE_C_FLAGS_RELEASE="/MT /O2 /Ob2 /DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="/MT /O2 /Ob2 /DNDEBUG" -DSTATIC_LINK_CRT=ON -DENABLE_SHARED=OFF -DENABLE_CLI=ON -DENABLE_ASSEMBLY=ON -DEXPORT_C_API=ON

if errorlevel 1 (
    echo ERROR: x265 configure failed.
    echo Check CMake output. It should mention NASM.
    exit /b 1
)

echo.
echo === Build x265 ===

cmake --build "%X265_BUILD%" --config Release -- /p:RuntimeLibrary=MultiThreaded

if errorlevel 1 (
    echo ERROR: x265 build failed.
    exit /b 1
)

echo.
echo === Copy x265 files ===

set "X265_LIB="

if exist "%X265_BUILD%\Release\x265-static.lib" set "X265_LIB=%X265_BUILD%\Release\x265-static.lib"
if not defined X265_LIB if exist "%X265_BUILD%\Release\libx265.lib" set "X265_LIB=%X265_BUILD%\Release\libx265.lib"
if not defined X265_LIB if exist "%X265_BUILD%\Release\x265.lib" set "X265_LIB=%X265_BUILD%\Release\x265.lib"

if not defined X265_LIB (
    for /f "delims=" %%F in ('dir /s /b "%X265_BUILD%\*.lib" 2^>nul') do (
        if /i not "%%~nxF"=="x265-shared.lib" (
            if not defined X265_LIB set "X265_LIB=%%F"
        )
    )
)

if not defined X265_LIB (
    echo ERROR: x265 static library not found.
    dir /s /b "%X265_BUILD%\*.lib" 2>nul
    exit /b 1
)

copy /Y "%X265_LIB%" "%THIRD%\lib\x265-static.lib" >nul

if not exist "%X265_SRC%\x265.h" (
    echo ERROR: x265.h not found:
    echo %X265_SRC%\x265.h
    exit /b 1
)

copy /Y "%X265_SRC%\x265.h" "%THIRD%\include\x265.h" >nul

set "X265_CONFIG="

if exist "%X265_BUILD%\x265_config.h" set "X265_CONFIG=%X265_BUILD%\x265_config.h"
if not defined X265_CONFIG if exist "%X265_BUILD%\Release\x265_config.h" set "X265_CONFIG=%X265_BUILD%\Release\x265_config.h"

if not defined X265_CONFIG (
    for /f "delims=" %%F in ('dir /s /b "%X265_BUILD%\x265_config.h" 2^>nul') do (
        if not defined X265_CONFIG set "X265_CONFIG=%%F"
    )
)

if not defined X265_CONFIG (
    echo ERROR: x265_config.h not found.
    dir /s /b "%X265_BUILD%\x265_config.h" 2>nul
    exit /b 1
)

copy /Y "%X265_CONFIG%" "%THIRD%\include\x265_config.h" >nul

set "X265_EXE="

if exist "%X265_BUILD%\Release\x265.exe" set "X265_EXE=%X265_BUILD%\Release\x265.exe"

if not defined X265_EXE (
    for /f "delims=" %%F in ('dir /s /b "%X265_BUILD%\x265.exe" 2^>nul') do (
        if not defined X265_EXE set "X265_EXE=%%F"
    )
)

if defined X265_EXE (
    copy /Y "%X265_EXE%" "%THIRD%\bin\x265.exe" >nul
)

echo x265 lib=%X265_LIB%
echo x265 config=%X265_CONFIG%

echo.
echo === Check x265 static CRT ===

dumpbin /directives "%THIRD%\lib\x265-static.lib" | findstr /i "MSVCRT MD_DynamicRelease" >nul
if not errorlevel 1 (
    echo ERROR: x265-static.lib still imports dynamic CRT.
    dumpbin /directives "%THIRD%\lib\x265-static.lib" | findstr /i "DEFAULTLIB"
    exit /b 1
)

echo x265 CRT check passed.

echo.
echo === Check x265 AVX2 on this machine ===

if defined X265_EXE (
    "%X265_EXE%" -V 2>&1 | findstr /i "AVX2" >nul
    if errorlevel 1 (
        echo WARNING: x265 -V does not show AVX2.
        echo Possible reasons: CPU has no AVX2, NASM was not enabled, or output format changed.
        "%X265_EXE%" -V
    ) else (
        echo x265 -V shows AVX2.
    )
) else (
    echo WARNING: x265.exe not found, AVX2 runtime check skipped.
)

echo.
echo === Configure libheif static library with x265 ===

cmake -S "%HEIF_SRC%" -B "%HEIF_BUILD%" -G "Visual Studio 17 2022" -A x64 -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DCMAKE_INSTALL_PREFIX="%THIRD%" -DCMAKE_C_FLAGS="/utf-8" -DCMAKE_CXX_FLAGS="/utf-8" -DCMAKE_C_FLAGS_RELEASE="/MT /O2 /Ob2 /DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="/MT /O2 /Ob2 /DNDEBUG" -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF -DWITH_EXAMPLES=OFF -DWITH_EXAMPLE_HEIF_THUMB=OFF -DWITH_EXAMPLE_HEIF_VIEW=OFF -DWITH_GDK_PIXBUF=OFF -DBUILD_DOCUMENTATION=OFF -DENABLE_PLUGIN_LOADING=OFF -DWITH_X265=ON -DWITH_X265_PLUGIN=OFF -DWITH_LIBDE265=OFF -DWITH_AOM_DECODER=OFF -DWITH_AOM_ENCODER=OFF -DWITH_DAV1D=OFF -DWITH_SvtEnc=OFF -DWITH_RAV1E=OFF -DWITH_KVAZAAR=OFF -DWITH_JPEG_DECODER=OFF -DWITH_JPEG_ENCODER=OFF -DWITH_OPENJPEG_DECODER=OFF -DWITH_OPENJPEG_ENCODER=OFF -DWITH_FFMPEG_DECODER=OFF -DX265_INCLUDE_DIR="%THIRD%\include" -DX265_LIBRARY="%THIRD%\lib\x265-static.lib"

if errorlevel 1 (
    echo ERROR: libheif configure failed.
    exit /b 1
)

echo.
echo === Build libheif target heif ===

cmake --build "%HEIF_BUILD%" --config Release --target heif -- /p:RuntimeLibrary=MultiThreaded

if errorlevel 1 (
    echo ERROR: libheif build failed.
    exit /b 1
)

echo.
echo === Install libheif ===

cmake --install "%HEIF_BUILD%" --config Release

if errorlevel 1 (
    echo ERROR: libheif install failed.
    exit /b 1
)

echo.
echo === Fallback copy heif.lib if needed ===

if not exist "%THIRD%\lib\heif.lib" (
    set "HEIF_LIB="

    for /f "delims=" %%F in ('dir /s /b "%HEIF_BUILD%\heif.lib" 2^>nul') do (
        if not defined HEIF_LIB set "HEIF_LIB=%%F"
    )

    if not defined HEIF_LIB (
        for /f "delims=" %%F in ('dir /s /b "%HEIF_BUILD%\*.lib" 2^>nul') do (
            if /i "%%~nxF"=="heif.lib" (
                if not defined HEIF_LIB set "HEIF_LIB=%%F"
            )
        )
    )

    if not defined HEIF_LIB (
        echo ERROR: heif.lib not found.
        dir /s /b "%HEIF_BUILD%\*.lib" 2>nul
        exit /b 1
    )

    copy /Y "!HEIF_LIB!" "%THIRD%\lib\heif.lib" >nul
)

echo.
echo === Fallback copy heif.h if needed ===

if not exist "%THIRD%\include\libheif\heif.h" (
    set "HEIF_H="

    for /f "delims=" %%F in ('dir /s /b "%HEIF_SRC%\heif.h" 2^>nul') do (
        if not defined HEIF_H set "HEIF_H=%%F"
    )

    if not defined HEIF_H (
        for /f "delims=" %%F in ('dir /s /b "%HEIF_SRC%\libheif\heif.h" 2^>nul') do (
            if not defined HEIF_H set "HEIF_H=%%F"
        )
    )

    if not defined HEIF_H (
        for /f "delims=" %%F in ('dir /s /b "%HEIF_SRC%\libheif\api\libheif\heif.h" 2^>nul') do (
            if not defined HEIF_H set "HEIF_H=%%F"
        )
    )

    if not defined HEIF_H (
        echo ERROR: heif.h not found.
        dir /s /b "%HEIF_SRC%\heif.h" 2>nul
        exit /b 1
    )

    copy /Y "!HEIF_H!" "%THIRD%\include\libheif\heif.h" >nul
)

echo.
echo === Final check ===

if not exist "%THIRD%\include\x265.h" (
    echo ERROR: missing thirdparty\include\x265.h
    exit /b 1
)

if not exist "%THIRD%\include\x265_config.h" (
    echo ERROR: missing thirdparty\include\x265_config.h
    exit /b 1
)

if not exist "%THIRD%\include\libheif\heif.h" (
    echo ERROR: missing thirdparty\include\libheif\heif.h
    exit /b 1
)

if not exist "%THIRD%\lib\x265-static.lib" (
    echo ERROR: missing thirdparty\lib\x265-static.lib
    exit /b 1
)

if not exist "%THIRD%\lib\heif.lib" (
    echo ERROR: missing thirdparty\lib\heif.lib
    exit /b 1
)

echo.
echo === Done ===
echo %THIRD%\include\x265.h
echo %THIRD%\include\x265_config.h
echo %THIRD%\include\libheif\heif.h
echo %THIRD%\lib\x265-static.lib
echo %THIRD%\lib\heif.lib

if exist "%THIRD%\bin\x265.exe" (
    echo %THIRD%\bin\x265.exe
)

echo.
echo x265 was built with ENABLE_ASSEMBLY=ON.
echo x265 will automatically use AVX2 on CPUs that support AVX2.
echo.

endlocal
exit /b 0
