; Usage: makensis -DVERSION=1.1.0 -DPLUGIN="full path to the built x86_64-win\DKC LAB Vox Effect.vst3 file" -DOUT=Setup.exe setup.nsi
Unicode true
!include MUI2.nsh
!include x64.nsh
!include FileFunc.nsh
Name "DKC LAB Vox Effect ${VERSION}"
OutFile "${OUT}"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "DKC LAB Vox Effect"
VIAddVersionKey "CompanyName" "DKC"
VIAddVersionKey "FileDescription" "DKC LAB Vox Effect installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "DKC"
!define DLL "DKC LAB Vox Effect.vst3"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\DKC LAB Vox Effect"
!define MUI_FINISHPAGE_TITLE "Vox Effect ${VERSION} is installed"
!define MUI_FINISHPAGE_TEXT "If FL Studio is open, save your project and restart it to use this version.$\r$\n$\r$\nFirst time? In FL Studio, open Options > Manage plugins > Find installed plugins."
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "Vox Effect needs 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
FunctionEnd

Section
  SetRegView 64
  SetOutPath "$COMMONFILES64\VST3\${DLL}\Contents\x86_64-win"
  Delete "$OUTDIR\*.old"
  IfFileExists "$OUTDIR\${DLL}" 0 fresh
    ; Windows lets a loaded plugin be renamed but not overwritten, so FL Studio can stay open.
    System::Call 'kernel32::GetTickCount() i .r0'
    ClearErrors
    Rename "$OUTDIR\${DLL}" "$OUTDIR\$0.old"
    IfErrors 0 moved
      MessageBox MB_ICONSTOP "The old version is in use. Close FL Studio and run this again." /SD IDOK
      Abort
    moved:
  fresh:
  File "/oname=${DLL}" "${PLUGIN}"
  Delete /REBOOTOK "$OUTDIR\$0.old"
  CreateDirectory "$PROGRAMFILES64\DKC LAB\Vox Effect"
  WriteUninstaller "$PROGRAMFILES64\DKC LAB\Vox Effect\Uninstall.exe"
  WriteRegStr HKLM "${UNKEY}" "DisplayName" "DKC LAB Vox Effect"
  WriteRegStr HKLM "${UNKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNKEY}" "Publisher" "DKC"
  WriteRegStr HKLM "${UNKEY}" "UninstallString" '"$PROGRAMFILES64\DKC LAB\Vox Effect\Uninstall.exe"'
  WriteRegDWORD HKLM "${UNKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNKEY}" "NoRepair" 1
SectionEnd

Section Uninstall
  SetRegView 64
  Delete /REBOOTOK "$COMMONFILES64\VST3\${DLL}\Contents\x86_64-win\${DLL}"
  Delete /REBOOTOK "$COMMONFILES64\VST3\${DLL}\Contents\x86_64-win\*.old"
  RMDir "$COMMONFILES64\VST3\${DLL}\Contents\x86_64-win"
  RMDir "$COMMONFILES64\VST3\${DLL}\Contents"
  RMDir "$COMMONFILES64\VST3\${DLL}"
  Delete "$PROGRAMFILES64\DKC LAB\Vox Effect\Uninstall.exe"
  RMDir "$PROGRAMFILES64\DKC LAB\Vox Effect"
  RMDir "$PROGRAMFILES64\DKC LAB"
  DeleteRegKey HKLM "${UNKEY}"
SectionEnd
