@echo off
rem split build (port/tools/recbuild.py: generated units in parallel, changed ones only; old one-file line in .bak-1129split)
rem builds port/bin/qdos.dll (DOS draw-order C, port/native/qdos.c) after the qsort self-test passes
cd /d %~dp0..\port\native
C:\Games\Tools\zig\zig.exe cc -O2 -DQDOS_SELFTEST -target x86_64-windows-gnu qdos.c -o qdos_test.exe && .\qdos_test.exe && py -3.13 -I ..\tools\recbuild.py dll
