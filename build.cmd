@echo off
rem SPDX-License-Identifier: BSD-3-Clause
rem Build Banana Video with Open Watcom 2. Run in this folder. Output: bin\, log: build.log
if "%WATCOM%" == "" set WATCOM=C:\WATCOM
set PATH=%WATCOM%\binp;%WATCOM%\binw;%PATH%
set BEGINLIBPATH=%WATCOM%\binp\dll;
set EDPATH=%WATCOM%\eddat
if not exist bin mkdir bin
if not exist bin\d mkdir bin\d
if not exist bin\e mkdir bin\e
echo Banana Video build > build.log
rem empty input: wmake must not wait on a "delete this file?" prompt after an error
wmake -h -a < NUL >> build.log 2>&1
if errorlevel 1 goto fail
echo BUILD OK >> build.log
goto end
:fail
echo BUILD FAILED >> build.log
:end
type build.log
