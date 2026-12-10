#!/bin/sh
# 설치파일(NSIS)과 portable zip 을 dist/ 에 만든다.
# 함께 넣는 프로그램은 각 프로젝트의 공식 배포 파일을 받아 경로를 넘긴다.
#
# 사용법: sh make_dist.sh <yt-dlp.exe> <ffmpeg 폴더> <deno.exe>
#   <ffmpeg 폴더> : yt-dlp/FFmpeg-Builds 의 ffmpeg-master-latest-win64-gpl-shared.zip 을
#                   푼 폴더 (안에 bin\ 과 LICENSE.txt 가 있는 폴더)
#   <deno.exe>    : denoland/deno 의 deno-x86_64-pc-windows-msvc.zip 을 푼 파일
set -e
ROOT=$(cd "$(dirname "$0")" && pwd)
YTDLP="$1"; FFDIR="$2"; DENO="$3"
if [ ! -f "$YTDLP" ] || [ ! -f "$FFDIR/bin/ffmpeg.exe" ] || [ ! -f "$DENO" ]; then
    echo "사용법: sh make_dist.sh <yt-dlp.exe> <ffmpeg 폴더> <deno.exe>" >&2
    exit 1
fi
VER=$(sed -n 's/^!define APPVER "\(.*\)"/\1/p' "$ROOT/installer/installer.nsi")

sh "$ROOT/src/build.sh"

# 설치 스크립트가 읽는 재료 폴더
STAGE="$ROOT/installer/stage"
rm -rf "$STAGE"
mkdir -p "$STAGE/ffmpeg"
cp -f "$ROOT/src/video_downloader.exe" "$ROOT/src/app.ico" "$STAGE/"
cp -f "$ROOT/installer/README.txt" "$ROOT/installer/THIRD_PARTY_NOTICES.txt" "$STAGE/"
cp -f "$YTDLP" "$STAGE/yt-dlp.exe"
cp -f "$DENO" "$STAGE/deno.exe"
cp -f "$FFDIR/bin/ffmpeg.exe" "$FFDIR/bin/ffprobe.exe" "$FFDIR"/bin/*.dll "$FFDIR/LICENSE.txt" "$STAGE/ffmpeg/"

mkdir -p "$ROOT/dist"

# 설치파일
(cd "$ROOT/installer" && makensis -V2 -INPUTCHARSET UTF8 installer.nsi)
mv -f "$ROOT/installer/VideoDownloader_Setup_$VER.exe" "$ROOT/dist/"

# portable zip
ZROOT="$ROOT/installer/zipstage"
rm -rf "$ZROOT"
mkdir -p "$ZROOT/VideoDownloader/ffmpeg"
cp -f "$STAGE/video_downloader.exe" "$STAGE/yt-dlp.exe" "$STAGE/deno.exe" \
      "$STAGE/README.txt" "$STAGE/THIRD_PARTY_NOTICES.txt" "$ZROOT/VideoDownloader/"
cp -f "$STAGE"/ffmpeg/* "$ZROOT/VideoDownloader/ffmpeg/"
ZIP="$ROOT/dist/VideoDownloader_${VER}_portable.zip"
if [ -f "$ZIP" ]; then mv -f "$ZIP" "$ZIP.old"; fi
(cd "$ZROOT" && zip -q -9 -r "$ZIP" VideoDownloader)

ls -l "$ROOT/dist"
