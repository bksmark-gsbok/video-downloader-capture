Unicode true
SetCompressor /SOLID lzma
ManifestDPIAware true
!include "MUI2.nsh"

!define APPNAME "동영상 다운로더"
!define APPVER "1.2.0"
!define APPEXE "video_downloader.exe"
!define APPCLASS "VideoDownloaderMainWnd"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\VideoDownloaderLocal"
!define APPKEY "Software\VideoDownloaderLocal"

Name "${APPNAME} ${APPVER}"
OutFile "VideoDownloader_Setup_${APPVER}.exe"
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\Programs\VideoDownloader"
InstallDirRegKey HKCU "${APPKEY}" "InstallDir"
BrandingText "${APPNAME} ${APPVER}"

VIProductVersion "1.2.0.0"
VIAddVersionKey "ProductName" "Video Downloader"
VIAddVersionKey "FileDescription" "Video Downloader Setup"
VIAddVersionKey "FileVersion" "1.2.0.0"
VIAddVersionKey "ProductVersion" "1.2.0.0"
VIAddVersionKey "LegalCopyright" ""

!define MUI_ICON "stage\app.ico"
!define MUI_UNICON "stage\app.ico"
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_NODESC

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APPEXE}"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Korean"

Function .onInit
  FindWindow $0 "${APPCLASS}" ""
  StrCmp $0 0 notRunning
    MessageBox MB_OK|MB_ICONEXCLAMATION "${APPNAME}가 실행 중입니다.$\r$\n프로그램을 종료한 뒤 설치를 다시 실행해 주세요."
    Abort
  notRunning:
FunctionEnd

Function un.onInit
  FindWindow $0 "${APPCLASS}" ""
  StrCmp $0 0 notRunning
    MessageBox MB_OK|MB_ICONEXCLAMATION "${APPNAME}가 실행 중입니다.$\r$\n프로그램을 종료한 뒤 다시 시도해 주세요."
    Abort
  notRunning:
FunctionEnd

Section "프로그램 (필수)" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "stage\video_downloader.exe"
  File "stage\README.txt"
  File "stage\THIRD_PARTY_NOTICES.txt"
  File "stage\deno.exe"
  SetOutPath "$INSTDIR\ffmpeg"
  File "stage\ffmpeg\ffmpeg.exe"
  File "stage\ffmpeg\ffprobe.exe"
  File "stage\ffmpeg\*.dll"
  File "stage\ffmpeg\LICENSE.txt"
  SetOutPath "$INSTDIR"
  ; 이미 있는 yt-dlp.exe 는 (프로그램에서 업데이트했을 수 있으므로) 덮어쓰지 않음
  IfFileExists "$INSTDIR\yt-dlp.exe" skipYtdlp
    File "stage\yt-dlp.exe"
  skipYtdlp:

  WriteRegStr HKCU "${APPKEY}" "InstallDir" "$INSTDIR"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  CreateDirectory "$SMPROGRAMS\${APPNAME}"
  CreateShortCut "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk" "$INSTDIR\${APPEXE}"
  CreateShortCut "$SMPROGRAMS\${APPNAME}\${APPNAME} 제거.lnk" "$INSTDIR\uninstall.exe"

  WriteRegStr HKCU "${UNINSTKEY}" "DisplayName" "${APPNAME}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayVersion" "${APPVER}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\${APPEXE}"
  WriteRegStr HKCU "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoRepair" 1
SectionEnd

Section "바탕 화면 바로 가기" SecDesktop
  CreateShortCut "$DESKTOP\${APPNAME}.lnk" "$INSTDIR\${APPEXE}"
SectionEnd

Section "Uninstall"
  Delete "$INSTDIR\video_downloader.exe"
  Delete "$INSTDIR\yt-dlp.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\THIRD_PARTY_NOTICES.txt"
  Delete "$INSTDIR\deno.exe"
  Delete "$INSTDIR\ffmpeg\ffmpeg.exe"
  Delete "$INSTDIR\ffmpeg\ffprobe.exe"
  Delete "$INSTDIR\ffmpeg\*.dll"
  Delete "$INSTDIR\ffmpeg\LICENSE.txt"
  RMDir "$INSTDIR\ffmpeg"
  Delete "$INSTDIR\video_downloader.log"
  Delete "$INSTDIR\uninstall.exe"
  ; videos, captures 폴더와 그 밖의 파일은 남겨 둠 (폴더가 비어 있을 때만 삭제됨)
  RMDir "$INSTDIR"

  Delete "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk"
  Delete "$SMPROGRAMS\${APPNAME}\${APPNAME} 제거.lnk"
  RMDir "$SMPROGRAMS\${APPNAME}"
  Delete "$DESKTOP\${APPNAME}.lnk"

  DeleteRegKey HKCU "${UNINSTKEY}"
  DeleteRegKey HKCU "${APPKEY}"
SectionEnd
