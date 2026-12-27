@echo off
rem Build and run the property tests. They clean nothing and change no settings.
rem Usage: tests\unit\run.bat [path\to\msvc] [seed] [part of a rule's name]
setlocal enableextensions
cd /d "%~dp0..\.."

set "MSVC_ROOT=%~1"
if "%MSVC_ROOT%"=="" set "MSVC_ROOT=%CD%\tools\msvc"
if not exist "%MSVC_ROOT%\setup_x64.bat" (
	echo Portable MSVC not found at "%MSVC_ROOT%".
	exit /b 2
)
call "%MSVC_ROOT%\setup_x64.bat" >nul

set "ROUTINE=routine\src"
if not exist "%ROUTINE%\routine.c" set "ROUTINE=..\routine\src"

set "OBJ=x64\Tests"
if not exist "%OBJ%" mkdir "%OBJ%"
del /q "%OBJ%\*.obj" "%OBJ%\tests.exe" 2>nul
type nul > "%OBJ%\memreduct.ini"
copy /y bin\memreduct.lng "%OBJ%" >nul || exit /b 2

set DEFS=/DMICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS /D_UNICODE /DUNICODE /DWIN32_LEAN_AND_MEAN /DAPP_HAVE_AUTORUN /DAPP_HAVE_SKIPUAC /DAPP_HAVE_TRAY /DAPP_HAVE_UPDATES /DNDEBUG
set CFLAGS=/nologo /c /W3 /O2 /MT /Zi /Gy /Gz /std:clatest /Zc:preprocessor /I%ROUTINE% /Isrc /Fo%OBJ%\ /Fd%OBJ%\vc.pdb

rem every module except the program's entry point
set SOURCES=
for %%f in (src\*.c) do if /i not "%%~nf"=="main" call set SOURCES=%%SOURCES%% %%f

cl %CFLAGS% %DEFS% %SOURCES% tests\unit\*.c %ROUTINE%\routine.c %ROUTINE%\rapp.c > "%OBJ%\build.log" 2>&1 || (type "%OBJ%\build.log" & exit /b 2)
rc /nologo /d _UNICODE /d UNICODE /d _WIN64 /i %ROUTINE% /i src /fo %OBJ%\resource.res src\resource.rc >nul || exit /b 2
link /nologo /SUBSYSTEM:CONSOLE /OPT:REF /DEBUG /MAP:%OBJ%\tests.map /OUT:%OBJ%\tests.exe %OBJ%\*.obj %OBJ%\resource.res kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib > "%OBJ%\link.log" 2>&1 || (type "%OBJ%\link.log" & exit /b 2)

"%OBJ%\tests.exe" %2 %3
