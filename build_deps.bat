@echo off
chcp 65001 >nul
setlocal EnableExtensions EnableDelayedExpansion

set "ROOT=G:\VisualStudioProjects\ImageToHeicConverterGUI"
set "X265_SRC=%ROOT%\extern\x265\source"
set "HEIF_SRC=%ROOT%\extern\libheif"
set "BUILD_DIR=%ROOT%\build"
set "THIRD=%ROOT%\thirdparty"

echo.
echo === 检查源码目录 ===

if not exist "%X265_SRC%\CMakeLists.txt" (
    echo 找不到 x265 CMakeLists.txt:
    echo %X265_SRC%\CMakeLists.txt
    exit /b 1
)

if not exist "%HEIF_SRC%\CMakeLists.txt" (
    echo 找不到 libheif CMakeLists.txt:
    echo %HEIF_SRC%\CMakeLists.txt
    exit /b 1
)

echo.
echo === 清理旧构建和旧产物 ===

if exist "%BUILD_DIR%\x265" rmdir /s /q "%BUILD_DIR%\x265"
if exist "%BUILD_DIR%\libheif" rmdir /s /q "%BUILD_DIR%\libheif"
if exist "%THIRD%" rmdir /s /q "%THIRD%"

mkdir "%BUILD_DIR%" 2>nul
mkdir "%THIRD%\include" 2>nul
mkdir "%THIRD%\include\libheif" 2>nul
mkdir "%THIRD%\lib" 2>nul

echo.
echo === 配置 x265 静态库，强制 /MT ===

cmake -S "%X265_SRC%" -B "%BUILD_DIR%\x265" ^
  -G "Visual Studio 17 2022" -A x64 ^
  -DCMAKE_POLICY_DEFAULT_CMP0091=NEW ^
  -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded ^
  -DCMAKE_C_FLAGS="/utf-8" ^
  -DCMAKE_CXX_FLAGS="/utf-8" ^
  -DCMAKE_C_FLAGS_RELEASE="/MT /O2 /Ob2 /DNDEBUG" ^
  -DCMAKE_CXX_FLAGS_RELEASE="/MT /O2 /Ob2 /DNDEBUG" ^
  -DSTATIC_LINK_CRT=ON ^
  -DENABLE_SHARED=OFF ^
  -DENABLE_CLI=OFF ^
  -DENABLE_ASSEMBLY=OFF ^
  -DEXPORT_C_API=ON

if errorlevel 1 (
    echo x265 配置失败
    exit /b 1
)

echo.
echo === 编译 x265 ===

cmake --build "%BUILD_DIR%\x265" --config Release -- /p:RuntimeLibrary=MultiThreaded

if errorlevel 1 (
    echo x265 编译失败
    exit /b 1
)

echo.
echo === 自动复制 x265 产物 ===

set "X265_LIB="

if exist "%BUILD_DIR%\x265\Release\x265-static.lib" set "X265_LIB=%BUILD_DIR%\x265\Release\x265-static.lib"
if not defined X265_LIB if exist "%BUILD_DIR%\x265\Release\libx265.lib" set "X265_LIB=%BUILD_DIR%\x265\Release\libx265.lib"
if not defined X265_LIB if exist "%BUILD_DIR%\x265\Release\x265.lib" set "X265_LIB=%BUILD_DIR%\x265\Release\x265.lib"

if not defined X265_LIB (
    for /f "delims=" %%F in ('dir /s /b "%BUILD_DIR%\x265\*.lib" 2^>nul') do (
        if /i not "%%~nxF"=="x265-shared.lib" (
            if not defined X265_LIB set "X265_LIB=%%F"
        )
    )
)

if not defined X265_LIB (
    echo 没找到 x265 静态库
    dir /s /b "%BUILD_DIR%\x265\*.lib"
    exit /b 1
)

copy /Y "%X265_LIB%" "%THIRD%\lib\x265-static.lib" >nul

if not exist "%X265_SRC%\x265.h" (
    echo 没找到 x265.h:
    echo %X265_SRC%\x265.h
    exit /b 1
)

copy /Y "%X265_SRC%\x265.h" "%THIRD%\include\x265.h" >nul

set "X265_CONFIG="

if exist "%BUILD_DIR%\x265\x265_config.h" set "X265_CONFIG=%BUILD_DIR%\x265\x265_config.h"
if not defined X265_CONFIG if exist "%BUILD_DIR%\x265\Release\x265_config.h" set "X265_CONFIG=%BUILD_DIR%\x265\Release\x265_config.h"

if not defined X265_CONFIG (
    for /f "delims=" %%F in ('dir /s /b "%BUILD_DIR%\x265\x265_config.h" 2^>nul') do (
        if not defined X265_CONFIG set "X265_CONFIG=%%F"
    )
)

if not defined X265_CONFIG (
    echo 没找到 x265_config.h
    dir /s /b "%BUILD_DIR%\x265\x265_config.h"
    exit /b 1
)

copy /Y "%X265_CONFIG%" "%THIRD%\include\x265_config.h" >nul

echo x265-static.lib = %X265_LIB%
echo x265_config.h   = %X265_CONFIG%

echo.
echo === 检查 x265 是否仍带动态 CRT 导入 ===

dumpbin /directives "%THIRD%\lib\x265-static.lib" | findstr /i "MSVCRT MD_DynamicRelease" >nul

if not errorlevel 1 (
    echo.
    echo x265-static.lib 仍然带动态 CRT 指令，停止。
    echo 请确认你是在 x64 Native Tools Command Prompt for VS 2022 里运行本脚本。
    echo.
    dumpbin /directives "%THIRD%\lib\x265-static.lib" | findstr /i "DEFAULTLIB"
    exit /b 1
)

echo x265 CRT 检查通过。

echo.
echo === 配置 libheif 静态库，关闭 tests 和 examples ===

cmake -S "%HEIF_SRC%" -B "%BUILD_DIR%\libheif" ^
  -G "Visual Studio 17 2022" -A x64 ^
  -DCMAKE_POLICY_DEFAULT_CMP0091=NEW ^
  -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded ^
  -DCMAKE_INSTALL_PREFIX="%THIRD%" ^
  -DCMAKE_C_FLAGS="/utf-8" ^
  -DCMAKE_CXX_FLAGS="/utf-8" ^
  -DCMAKE_C_FLAGS_RELEASE="/MT /O2 /Ob2 /DNDEBUG" ^
  -DCMAKE_CXX_FLAGS_RELEASE="/MT /O2 /Ob2 /DNDEBUG" ^
  -DBUILD_SHARED_LIBS=OFF ^
  -DBUILD_TESTING=OFF ^
  -DWITH_EXAMPLES=OFF ^
  -DWITH_EXAMPLE_HEIF_THUMB=OFF ^
  -DWITH_EXAMPLE_HEIF_VIEW=OFF ^
  -DWITH_GDK_PIXBUF=OFF ^
  -DBUILD_DOCUMENTATION=OFF ^
  -DENABLE_PLUGIN_LOADING=OFF ^
  -DWITH_X265=ON ^
  -DWITH_X265_PLUGIN=OFF ^
  -DWITH_LIBDE265=OFF ^
  -DWITH_AOM_DECODER=OFF ^
  -DWITH_AOM_ENCODER=OFF ^
  -DWITH_DAV1D=OFF ^
  -DWITH_SvtEnc=OFF ^
  -DWITH_RAV1E=OFF ^
  -DWITH_KVAZAAR=OFF ^
  -DWITH_JPEG_DECODER=OFF ^
  -DWITH_JPEG_ENCODER=OFF ^
  -DWITH_OPENJPEG_DECODER=OFF ^
  -DWITH_OPENJPEG_ENCODER=OFF ^
  -DWITH_FFMPEG_DECODER=OFF ^
  -DX265_INCLUDE_DIR="%THIRD%\include" ^
  -DX265_LIBRARY="%THIRD%\lib\x265-static.lib"

if errorlevel 1 (
    echo libheif 配置失败
    exit /b 1
)

echo.
echo === 编译 libheif 本体，不编译 examples/tests ===

cmake --build "%BUILD_DIR%\libheif" --config Release --target heif -- /p:RuntimeLibrary=MultiThreaded

if errorlevel 1 (
    echo libheif 编译失败
    exit /b 1
)

echo.
echo === 安装 libheif 头文件和库 ===

cmake --install "%BUILD_DIR%\libheif" --config Release

echo.
echo === 如果 install 没复制，自动查找并复制 heif.lib ===

if not exist "%THIRD%\lib\heif.lib" (
    set "HEIF_LIB="

    for /f "delims=" %%F in ('dir /s /b "%BUILD_DIR%\libheif\heif.lib" 2^>nul') do (
        if not defined HEIF_LIB set "HEIF_LIB=%%F"
    )

    if not defined HEIF_LIB (
        for /f "delims=" %%F in ('dir /s /b "%BUILD_DIR%\libheif\*.lib" 2^>nul') do (
            if /i "%%~nxF"=="heif.lib" (
                if not defined HEIF_LIB set "HEIF_LIB=%%F"
            )
        )
    )

    if not defined HEIF_LIB (
        echo 没找到 heif.lib
        dir /s /b "%BUILD_DIR%\libheif\*.lib"
        exit /b 1
    )

    copy /Y "!HEIF_LIB!" "%THIRD%\lib\heif.lib" >nul
)

echo.
echo === 如果 install 没复制，自动查找并复制 heif.h ===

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
        echo 没找到 heif.h
        dir /s /b "%HEIF_SRC%\heif.h"
        exit /b 1
    )

    copy /Y "!HEIF_H!" "%THIRD%\include\libheif\heif.h" >nul
)

echo.
echo === 最终检查 ===

if not exist "%THIRD%\include\x265.h" (
    echo 缺少 thirdparty\include\x265.h
    exit /b 1
)

if not exist "%THIRD%\include\x265_config.h" (
    echo 缺少 thirdparty\include\x265_config.h
    exit /b 1
)

if not exist "%THIRD%\include\libheif\heif.h" (
    echo 缺少 thirdparty\include\libheif\heif.h
    exit /b 1
)

if not exist "%THIRD%\lib\x265-static.lib" (
    echo 缺少 thirdparty\lib\x265-static.lib
    exit /b 1
)

if not exist "%THIRD%\lib\heif.lib" (
    echo 缺少 thirdparty\lib\heif.lib
    exit /b 1
)

echo.
echo === 检查是否还生成了 examples 项目 ===

if exist "%BUILD_DIR%\libheif\examples\heif-test.vcxproj" (
    echo 警告：仍生成了 examples\heif-test.vcxproj，但本脚本不会编译它。
)

echo.
echo === 完成 ===
echo %THIRD%\include\x265.h
echo %THIRD%\include\x265_config.h
echo %THIRD%\include\libheif\heif.h
echo %THIRD%\lib\x265-static.lib
echo %THIRD%\lib\heif.lib
echo.

endlocal
exit /b 0