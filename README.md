# 동영상 다운로더 · 화면 캡처

Windows용 작은 도구입니다. 한 창에서 두 가지 일을 합니다.

- **동영상 받기** — YouTube, Facebook(릴스 포함) 등의 주소를 붙여넣어 mp4로 저장합니다. 실제 다운로드는 [yt-dlp](https://github.com/yt-dlp/yt-dlp)가 하고, 이 프로그램은 그 앞에 붙는 창입니다.
- **화면 캡처** — 영역 캡처, 캡처 목록에서 골라 복사, 글자 추출(OCR), 복사한 텍스트 기록.

## 받기

[Releases](../../releases)에서 둘 중 하나를 받으세요. **필요한 것이 모두 들어 있어 따로 설치할 것이 없습니다.**

| 파일 | 설명 |
|---|---|
| `VideoDownloader_Setup_x.y.z.exe` | 설치파일. 관리자 권한 없이 설치되며 시작 메뉴 등록과 제거를 지원합니다. |
| `VideoDownloader_x.y.z_portable.zip` | 압축을 풀고 `video_downloader.exe`를 바로 실행합니다. |

서명되지 않은 프로그램이라 Windows가 "PC 보호" 경고를 띄울 수 있습니다. **추가 정보 → 실행**을 누르면 됩니다.

## 📁 저장 위치

받은 동영상과 캡처는 Windows의 **다운로드** 폴더 아래에 저장됩니다.

```
다운로드\VideoDownloader\videos      받은 동영상
다운로드\VideoDownloader\captures    캡처 이미지
```

- 다운로드 폴더를 다른 드라이브(D: 등)로 옮겨 쓰고 있다면 그 위치를 따릅니다.
- 프로그램의 **[저장 폴더 열기]**, **[캡처 폴더 열기]** 버튼으로 바로 열 수 있습니다.
- **[저장 위치 변경]** 버튼으로 다른 폴더를 고를 수 있고, 다음 실행 때도 기억합니다. 고른 폴더 안에 `videos`, `captures` 폴더가 만들어집니다.
- 프로그램을 제거해도 받은 동영상과 캡처는 지워지지 않습니다. (바꿔 둔 저장 위치 설정은 제거할 때 초기화됩니다.)

## 📦 파일 크기가 큰 이유

설치파일은 약 107MB, zip은 약 138MB이고, 설치하면 약 307MB를 차지합니다. 프로그램 자체는 0.1MB이고, 나머지는 함께 넣은 도구들입니다.

| 도구 | 크기 | 하는 일 |
|---|---|---|
| ffmpeg | 약 188MB | YouTube는 고화질 영상을 '영상'과 '소리'로 나눠 보내기 때문에, 둘을 하나의 mp4로 합치는 데 필요합니다. 수많은 영상·음성 형식을 다루는 부품이 들어 있어 큽니다. |
| Deno | 약 97MB | YouTube는 다운로드를 막으려고 영상 주소를 계산식(JavaScript)으로 감춰 둡니다. 이를 풀어내는 실행 엔진이며, 웹브라우저에 쓰이는 엔진 한 벌이 통째로 들어 있어 큽니다. |
| yt-dlp | 약 23MB | 동영상 사이트에서 영상을 찾아 받는 엔진입니다. |

이 도구들을 따로 설치하는 과정은 처음 쓰는 분께 어렵고 실패하기 쉬워서, 설치만 하면 바로 쓸 수 있도록 모두 넣었습니다.

## 사용법

### 동영상

1. 주소를 붙여넣고 **다운로드**를 누릅니다. 여러 개는 한 줄에 하나씩 넣습니다.
2. 갑자기 받아지지 않으면 **yt-dlp 업데이트**를 눌러 봅니다. 동영상 사이트가 바뀌면 받아지지 않다가, 업데이트하면 다시 되는 경우가 많습니다.

- 어디서나 재생되도록 H.264 mp4를 우선으로 받습니다.
- 로그인해야만 보이는 영상은 받을 수 없습니다.

### 캡처

단축키는 프로그램이 켜져 있는 동안(최소화 포함) 어디서나 동작합니다.

| 단축키 | 동작 |
|---|---|
| `Ctrl+Alt+A` | 영역 캡처. 드래그로 선택하고 `Esc`나 오른쪽 클릭으로 취소합니다. 저장과 동시에 클립보드에 복사됩니다. |
| `Ctrl+Alt+D` | 캡처 목록. 더블클릭·`Enter`·숫자키(1~9)로 고른 캡처를 복사하고, `Del`로 휴지통에 보냅니다. 목록에서 글자 추출(OCR)을 실행합니다. |
| `Ctrl+Alt+Q` | 복사한 텍스트 기록. 목록에서 고르면 쓰던 프로그램에 붙여넣습니다. |

- 글자 추출은 Windows 내장 글자 인식(Windows.Media.Ocr)을 사용하므로, Windows에 해당 언어의 글자 인식 기능이 설치되어 있어야 합니다.
- 복사한 텍스트 기록은 메모리에만 보관하며 프로그램을 끄면 사라집니다. 비밀번호 관리자 등이 기록하지 말라고 표시한 내용은 저장하지 않습니다.
- 트레이 아이콘은 없습니다. 창을 닫으면 단축키와 복사 기록도 멈추므로, 쓰는 동안은 최소화해 두세요.

## 빌드

Linux에서 mingw-w64로 교차 컴파일합니다. C와 Win32 API만 사용합니다.

```sh
sudo apt-get install gcc-mingw-w64-x86-64 nsis zip

# 실행 파일만 빌드 -> src/video_downloader.exe
sh src/build.sh

# 설치파일과 zip까지 만들기 -> dist/
# 함께 넣을 프로그램은 각 프로젝트의 공식 배포 파일을 받아 경로를 넘깁니다.
#   yt-dlp.exe : https://github.com/yt-dlp/yt-dlp/releases
#   ffmpeg     : https://github.com/yt-dlp/FFmpeg-Builds/releases (ffmpeg-master-latest-win64-gpl-shared.zip 을 푼 폴더)
#   deno.exe   : https://github.com/denoland/deno/releases (deno-x86_64-pc-windows-msvc.zip)
sh make_dist.sh /path/to/yt-dlp.exe /path/to/ffmpeg-master-latest-win64-gpl-shared /path/to/deno.exe
```

### 소스 구성

| 파일 | 내용 |
|---|---|
| `src/main.c` | 주 창, yt-dlp 실행과 출력 표시, 저장 위치, 단축키, 클립보드 |
| `src/capture.c` | 영역 캡처 화면 |
| `src/caplist.c` | 캡처 목록 창 |
| `src/ocr.c` | Windows 내장 OCR 호출 |
| `src/texthist.c` | 복사한 텍스트 기록 |
| `src/gdip.c` | PNG 저장·불러오기, 썸네일 (GDI+) |
| `installer/installer.nsi` | NSIS 설치 스크립트 |

## 지원 환경

Windows 10 / 11 (64비트)

## 함께 배포하는 프로그램과 라이선스

릴리스 파일에는 아래 프로그램의 공식 배포 파일이 수정 없이 들어 있습니다. 각각 자기 라이선스를 따르며, 자세한 내용은 함께 들어 있는 `THIRD_PARTY_NOTICES.txt`를 참고하세요.

- [yt-dlp](https://github.com/yt-dlp/yt-dlp) — The Unlicense
- [FFmpeg](https://ffmpeg.org/) ([yt-dlp/FFmpeg-Builds](https://github.com/yt-dlp/FFmpeg-Builds) 빌드) — GPLv3
- [Deno](https://github.com/denoland/deno) — MIT

## 참고

- 캡처 기능의 구성은 [찰칵(chalkak)](https://github.com/kimjkeun/chalkak)을 참고했습니다. 코드는 별도로 작성했습니다.
- 권리가 있는 콘텐츠만 받으세요. 각 서비스의 이용 약관과 저작권은 사용자가 확인해야 합니다.
