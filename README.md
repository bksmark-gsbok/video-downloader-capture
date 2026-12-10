# 동영상 다운로더 · 화면 캡처

Windows용 작은 도구입니다. 한 창에서 두 가지 일을 합니다.

- **동영상 받기** — YouTube, Facebook(릴스 포함) 등의 주소를 붙여넣어 mp4로 저장합니다. 실제 다운로드는 [yt-dlp](https://github.com/yt-dlp/yt-dlp)가 하고, 이 프로그램은 그 앞에 붙는 창입니다.
- **화면 캡처** — 영역 캡처, 캡처 목록에서 골라 복사, 글자 추출(OCR), 복사한 텍스트 기록.

C와 Win32 API만으로 작성했고 실행 파일 하나(약 130KB)로 동작합니다.

## 받기

[Releases](../../releases)에 두 가지 형태가 있습니다. 둘 다 `yt-dlp.exe`가 함께 들어 있습니다.

| 파일 | 설명 |
|---|---|
| `VideoDownloader_Setup_x.y.z.exe` | 설치파일. 관리자 권한 없이 설치되며 시작 메뉴 등록과 제거를 지원합니다. |
| `VideoDownloader_x.y.z_portable.zip` | 압축을 풀고 `video_downloader.exe`를 바로 실행합니다. |

서명되지 않은 프로그램이라 Windows가 실행 전에 경고를 띄울 수 있습니다.

## 사용법

### 동영상

1. 주소를 붙여넣고 **다운로드**를 누릅니다. 여러 개는 한 줄에 하나씩 넣습니다.
2. 갑자기 받아지지 않으면 **yt-dlp 업데이트**를 눌러 봅니다.

받은 파일은 프로그램 폴더 아래 `videos`에 저장됩니다.

- YouTube는 PC에 **ffmpeg**와 **JavaScript 런타임(Node.js 22 이상 또는 Deno)** 이 있어야 제대로 받아집니다. 프로그램을 켜면 기록 창에 인식 여부가 표시됩니다. `ffmpeg.exe`, `deno.exe`를 프로그램과 같은 폴더에 두어도 됩니다.
- 어디서나 재생되도록 H.264 mp4를 우선으로 받습니다.
- 로그인해야만 보이는 영상은 받을 수 없습니다.

### 캡처

단축키는 프로그램이 켜져 있는 동안(최소화 포함) 어디서나 동작합니다.

| 단축키 | 동작 |
|---|---|
| `Ctrl+Alt+A` | 영역 캡처. 드래그로 선택하고 `Esc`나 오른쪽 클릭으로 취소합니다. 저장과 동시에 클립보드에 복사됩니다. |
| `Ctrl+Alt+D` | 캡처 목록. 더블클릭·`Enter`·숫자키(1~9)로 고른 캡처를 복사하고, `Del`로 휴지통에 보냅니다. 목록에서 글자 추출(OCR)을 실행합니다. |
| `Ctrl+Alt+Q` | 복사한 텍스트 기록. 목록에서 고르면 쓰던 프로그램에 붙여넣습니다. |

- 캡처는 프로그램 폴더 아래 `captures`에 `capture_날짜_시간.png`로 저장됩니다.
- 글자 추출은 Windows 내장 글자 인식(Windows.Media.Ocr)을 사용하므로, Windows에 해당 언어의 글자 인식 기능이 설치되어 있어야 합니다.
- 복사한 텍스트 기록은 메모리에만 보관하며 프로그램을 끄면 사라집니다. 비밀번호 관리자 등이 기록하지 말라고 표시한 내용은 저장하지 않습니다.
- 트레이 아이콘은 없습니다. 창을 닫으면 단축키와 복사 기록도 멈추므로, 쓰는 동안은 최소화해 두세요.

## 빌드

Linux에서 mingw-w64로 교차 컴파일합니다.

```sh
sudo apt-get install gcc-mingw-w64-x86-64 nsis zip

# 실행 파일만 빌드 -> src/video_downloader.exe
sh src/build.sh

# 설치파일과 zip까지 만들기 -> dist/
# yt-dlp.exe 는 https://github.com/yt-dlp/yt-dlp/releases 에서 받아 경로를 넘깁니다.
sh make_dist.sh /path/to/yt-dlp.exe
```

### 소스 구성

| 파일 | 내용 |
|---|---|
| `src/main.c` | 주 창, yt-dlp 실행과 출력 표시, 단축키, 클립보드 |
| `src/capture.c` | 영역 캡처 화면 |
| `src/caplist.c` | 캡처 목록 창 |
| `src/ocr.c` | Windows 내장 OCR 호출 |
| `src/texthist.c` | 복사한 텍스트 기록 |
| `src/gdip.c` | PNG 저장·불러오기, 썸네일 (GDI+) |
| `installer/installer.nsi` | NSIS 설치 스크립트 |

## 지원 환경

Windows 10 / 11 (64비트)

## 참고

- 동영상 다운로드는 [yt-dlp](https://github.com/yt-dlp/yt-dlp)에 의존합니다. 릴리스에 포함된 `yt-dlp.exe`는 해당 프로젝트의 공식 배포 파일이며, 라이선스는 그쪽 저장소를 따릅니다.
- 캡처 기능의 구성은 [찰칵(chalkak)](https://github.com/kimjkeun/chalkak)을 참고했습니다. 코드는 별도로 작성했습니다.
- 권리가 있는 콘텐츠만 받으세요. 각 서비스의 이용 약관과 저작권은 사용자가 확인해야 합니다.
