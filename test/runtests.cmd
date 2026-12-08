@echo off
rem SPDX-License-Identifier: BSD-3-Clause
rem Copyright (c) 2026, OpenGRADD contributors
rem Copyright (c) 2026, Banana Video contributors
rem Console tests. They never change the display.
rem Usage, after build.cmd:   test\runtests.cmd C:\full\path\of\the\project      (log: bin\runtests.log)
if "%1"=="" goto usage
call %1\test\runsub.cmd %1 > %1\bin\runtests.log 2>&1
type %1\bin\runtests.log
goto end
:usage
echo usage: runtests.cmd C:\full\path\of\the\project
:end
