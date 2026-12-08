@echo off
rem SPDX-License-Identifier: BSD-3-Clause
rem Called by runtests.cmd; %1 = project folder.
set BEGINLIBPATH=%1\bin;
set T=%1\bin\bvtest.exe
echo ### parser and Gen9 decode
%T% conf
%T% gen9
%T% sync
%T% shape
%T% turn
%T% fit
echo ### helpers and PCI
%T% wrap
%T% pci
echo ### no setting: detection runs (on a machine without a supported GPU INIT must fail)
set BANANA_FB=
%T% initfail BANANAGD
echo ### bad setting
set BANANA_FB=0xE0000000,1024,768,8,1024
%T% initfail BANANAGD
echo ### good setting
set BANANA_FB=0xE0000000,1024,768,32,4096
set BANANA_LOG=%1\bin\core-note.log
if exist %1\bin\core-note.log del %1\bin\core-note.log
%T% dll BANANAGD -p
%T% robust BANANAGD
set BANANA_LOG=
echo ### shadow framebuffer
set BANANA_SHADOW=1
%T% shadow BANANAGD
set BANANA_SHADOW=
echo ### twin that always fails
%T% initfail BANANAFL
echo ### detection tool
%1\bin\bvprobe.exe
