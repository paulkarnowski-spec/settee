; Built by windows-installer.sh, which passes VERSION, DIST and OUT, and writes
; uninstall-files.nsh: the uninstaller removes only what was installed.
Unicode true
SetCompressor /SOLID lzma
!include MUI2.nsh
!include LogicLib.nsh
!define UNINST "Software\Microsoft\Windows\CurrentVersion\Uninstall\Settee"

Name "Settee"
OutFile "${OUT}"
RequestExecutionLevel user ; for this user only, so Windows needn't ask for an administrator
InstallDir "$LOCALAPPDATA\Programs\Settee"
InstallDirRegKey HKCU "${UNINST}" "InstallLocation"
BrandingText "Settee ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey ProductName "Settee"
VIAddVersionKey ProductVersion "${VERSION}"
VIAddVersionKey FileVersion "${VERSION}"
VIAddVersionKey FileDescription "Settee installer"
VIAddVersionKey LegalCopyright "GPL-3.0"

!define MUI_ICON "packaging\settee.ico"
!define MUI_UNICON "packaging\settee.ico"
!define MUI_COMPONENTSPAGE_NODESC
!define MUI_FINISHPAGE_RUN "$INSTDIR\settee.exe"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; A program that is running can't be written to.
!macro WaitUntilClosed dir
  ${Do}
    ${IfNot} ${FileExists} "${dir}\settee.exe"
      ${Break}
    ${EndIf}
    ClearErrors
    FileOpen $0 "${dir}\settee.exe" a
    ${IfNot} ${Errors}
      FileClose $0
      ${Break}
    ${EndIf}
    ${If} ${Cmd} `MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Settee is open. Close it, then try again." /SD IDCANCEL IDCANCEL`
      SetErrorLevel 2
      Quit
    ${EndIf}
  ${Loop}
!macroend

Section "Settee" Main
  SectionIn RO
  ; Take the previous version away first, so none of its files are left behind.
  ReadRegStr $R0 HKCU "${UNINST}" "InstallLocation"
  ${If} $R0 != ""
  ${AndIf} ${FileExists} "$R0\uninstall.exe"
    !insertmacro WaitUntilClosed "$R0"
    ExecWait '"$R0\uninstall.exe" /S _?=$R0' $1
    ${If} $1 != 0
      MessageBox MB_OK|MB_ICONSTOP "The previous version couldn't be removed, so nothing was installed." /SD IDOK
      SetErrorLevel 2
      Quit
    ${EndIf}
    Delete "$R0\uninstall.exe"
    RMDir "$R0"
  ${EndIf}
  !insertmacro WaitUntilClosed "$INSTDIR"

  SetOutPath "$INSTDIR"
  File /r "${DIST}\*"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateShortcut "$SMPROGRAMS\Settee.lnk" "$INSTDIR\settee.exe"

  WriteRegStr HKCU "${UNINST}" "DisplayName" "Settee"
  WriteRegStr HKCU "${UNINST}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINST}" "DisplayIcon" "$INSTDIR\settee.exe"
  WriteRegStr HKCU "${UNINST}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${UNINST}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINST}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST}" "NoRepair" 1
  SectionGetSize ${Main} $0
  WriteRegDWORD HKCU "${UNINST}" "EstimatedSize" $0
SectionEnd

Section /o "Desktop shortcut" Desktop
  CreateShortcut "$DESKTOP\Settee.lnk" "$INSTDIR\settee.exe"
SectionEnd

Function .onInit
  ${If} ${FileExists} "$DESKTOP\Settee.lnk" ; keep it when upgrading
    !insertmacro SelectSection ${Desktop}
  ${EndIf}
FunctionEnd

Section Uninstall
  !insertmacro WaitUntilClosed "$INSTDIR"
  !include "${FILES}"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Settee.lnk"
  Delete "$DESKTOP\Settee.lnk"
  DeleteRegKey HKCU "${UNINST}"
  ; Settings and watch history stay, for next time.
SectionEnd
