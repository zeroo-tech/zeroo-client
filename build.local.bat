@echo off
REM Per-machine toolchain paths for this PC (git-ignored).

REM Visual Studio 2019 Professional (x64 tools)
set "VCVARS=D:\Program Files (x86)\Microsoft Visual Studio\2019\Professional\VC\Auxiliary\Build\vcvars64.bat"

REM Qt 5.14.2 built from source with MSVC 2019 x64
set "QT_BIN=C:\Qt\Qt5.14.2\5.14.2\msvc2019_64\bin"
