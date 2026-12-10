#!/bin/sh
# 설치파일(NSIS)과 portable zip 을 dist/ 에 만든다.
# 사용법: sh make_dist.sh /path/to/yt-dlp.exe
set -e
ROOT=$(cd "$(dirname "$0")" && pwd)
YTDLP="$1"
if [ ! -f "$YTDLP" ]; then
    echo "사용법: sh make_dist.sh /path/to/yt-dlp.exe" >&2
    exit 1
fi
VER=$(sed -n 's/^!define APPVER "\(.*\)"/\1/p' "$ROOT/installer/installer.nsi")

sh "$ROOT/src/build.sh"

# 설치 스크립트가 읽는 재료 폴더
STAGE="$ROOT/installer/stage"
mkdir -p "$STAGE"
cp -f "$ROOT/src/video_downloader.exe" "$STAGE/video_downloader.exe"
cp -f "$ROOT/src/app.ico" "$STAGE/app.ico"
cp -f "$ROOT/installer/README.txt" "$STAGE/README.txt"
cp -f "$YTDLP" "$STAGE/yt-dlp.exe"

mkdir -p "$ROOT/dist"

# 설치파일
(cd "$ROOT/installer" && makensis -V2 -INPUTCHARSET UTF8 installer.nsi)
mv -f "$ROOT/installer/VideoDownloader_Setup_$VER.exe" "$ROOT/dist/"

# portable zip
ZIPDIR="$ROOT/installer/zipstage/VideoDownloader"
mkdir -p "$ZIPDIR"
cp -f "$STAGE/video_downloader.exe" "$STAGE/yt-dlp.exe" "$STAGE/README.txt" "$ZIPDIR/"
ZIP="$ROOT/dist/VideoDownloader_${VER}_portable.zip"
if [ -f "$ZIP" ]; then mv -f "$ZIP" "$ZIP.old"; fi
(cd "$ROOT/installer/zipstage" && zip -q -r "$ZIP" VideoDownloader)

ls -l "$ROOT/dist"
