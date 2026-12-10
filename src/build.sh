#!/bin/sh
# Windows 64비트용 빌드 (Linux 의 mingw-w64 교차 컴파일러 사용)
set -e
cd "$(dirname "$0")"
x86_64-w64-mingw32-windres app.rc -O coff -o app_res.o
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -finput-charset=UTF-8 -municode -mwindows \
    -static -static-libgcc main.c gdip.c capture.c caplist.c ocr.c texthist.c app_res.o \
    -o video_downloader.exe \
    -lgdiplus -lcomctl32 -lshlwapi -lshell32 -lole32 -ladvapi32 -luser32 -lgdi32 -lkernel32
x86_64-w64-mingw32-strip video_downloader.exe
ls -l video_downloader.exe
