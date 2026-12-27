@echo off
rem Prove rules about the source for all inputs. Needs cbmc.exe and Python.
rem Usage: tests\proofs\run.bat path\to\cbmc.exe [path\to\msvc] [part of a proof's name]
setlocal enableextensions
set "MSVC_ROOT=%~2"
if "%MSVC_ROOT%"=="" set "MSVC_ROOT=%~dp0..\..\tools\msvc"
if not exist "%MSVC_ROOT%\setup_x64.bat" (
	echo Portable MSVC not found at "%MSVC_ROOT%".
	exit /b 2
)
rem CBMC uses the C preprocessor
call "%MSVC_ROOT%\setup_x64.bat" >nul
python -B "%~dp0run.py" "%~1" %3
