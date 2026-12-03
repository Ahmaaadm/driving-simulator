; Windows installer for Driving Simulator (built by tools/build_release.sh windows with NSIS).
;   makensis -DVERSION=0.2 -DSRC=<folder with the exported game> -DOUT=<setup.exe> -DICON=<icon.ico> tools/installer.nsi
; Installs for the current user (no admin prompt) into %LOCALAPPDATA%\Programs\Driving Simulator,
; with Start Menu and Desktop shortcuts and an uninstaller in Windows' Apps list.
; The game updates itself by running a newer installer with /S /UPDATE: it waits for the game to
; close, replaces the old version's files and starts the new one. Saved settings, scores and the
; player's music live in %APPDATA%\Godot\app_userdata and are never touched.

Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"

!define APPNAME "Driving Simulator"
!define EXE "DrivingSimulator.exe"
!define DLL "libdrivingsim.windows.template_release.x86_64.dll"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\DrivingSimulator"

Name "${APPNAME}"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\Programs\${APPNAME}"
InstallDirRegKey HKCU "Software\${APPNAME}" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "${APPNAME} ${VERSION} · by malloc"

VIProductVersion "${VERSION}.0.0"
VIAddVersionKey "ProductName" "${APPNAME}"
VIAddVersionKey "FileDescription" "${APPNAME} installer"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "malloc"

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Start ${APPNAME}"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Var Updating

Section "Install"
	; An update started from the game: give the game a moment to close.
	${GetParameters} $0
	ClearErrors
	${GetOptions} $0 "/UPDATE" $1
	${IfNot} ${Errors}
		StrCpy $Updating "1"
		Sleep 2500
	${EndIf}

	; The old version's files go (only ours: the folder may have been chosen by the player).
	Delete "$INSTDIR\${EXE}"
	Delete "$INSTDIR\${DLL}"
	Delete "$INSTDIR\icon.ico"
	Delete "$INSTDIR\Uninstall.exe"

	SetOutPath "$INSTDIR"
	File "${SRC}\${EXE}"
	File "${SRC}\${DLL}"
	File /oname=icon.ico "${ICON}"
	WriteUninstaller "$INSTDIR\Uninstall.exe"

	CreateDirectory "$SMPROGRAMS\${APPNAME}"
	CreateShortcut "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk" "$INSTDIR\${EXE}" "" "$INSTDIR\icon.ico"
	CreateShortcut "$SMPROGRAMS\${APPNAME}\Uninstall ${APPNAME}.lnk" "$INSTDIR\Uninstall.exe"
	CreateShortcut "$DESKTOP\${APPNAME}.lnk" "$INSTDIR\${EXE}" "" "$INSTDIR\icon.ico"

	WriteRegStr HKCU "Software\${APPNAME}" "InstallDir" "$INSTDIR"
	WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${APPNAME}"
	WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
	WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "malloc"
	WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\icon.ico"
	WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
	WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
	WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
	WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
	WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
	${GetSize} "$INSTDIR" "/S=0K" $2 $3 $4
	WriteRegDWORD HKCU "${UNINSTALL_KEY}" "EstimatedSize" "$2"

	; After an update, back into the game.
	${If} $Updating == "1"
		Exec '"$INSTDIR\${EXE}"'
	${EndIf}
SectionEnd

Section "Uninstall"
	Delete "$INSTDIR\${EXE}"
	Delete "$INSTDIR\${DLL}"
	Delete "$INSTDIR\icon.ico"
	Delete "$INSTDIR\Uninstall.exe"
	RMDir "$INSTDIR"
	Delete "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk"
	Delete "$SMPROGRAMS\${APPNAME}\Uninstall ${APPNAME}.lnk"
	RMDir "$SMPROGRAMS\${APPNAME}"
	Delete "$DESKTOP\${APPNAME}.lnk"
	DeleteRegKey HKCU "${UNINSTALL_KEY}"
	DeleteRegKey HKCU "Software\${APPNAME}"
SectionEnd
