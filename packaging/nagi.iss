#ifndef MyAppVersion
  #define MyAppVersion "0.2.0"
#endif
[Setup]
AppId=Nagi.Native.Windows
AppName=Nagi
AppVersion={#MyAppVersion}
DefaultDirName={localappdata}\Programs\Nagi
DefaultGroupName=Nagi
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\dist
OutputBaseFilename=Nagi-windows-x64-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\Nagi.exe
CloseApplications=yes
RestartApplications=no
[Files]
Source: "..\build\Release\Nagi.exe"; DestDir: "{app}"; Flags: ignoreversion
[Icons]
Name: "{autoprograms}\Nagi"; Filename: "{app}\Nagi.exe"

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Existing, Expected: String;
begin
  if CurUninstallStep = usUninstall then
  begin
    Expected := '"' + ExpandConstant('{app}\Nagi.exe') + '"';
    if RegQueryStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'Nagi', Existing) then
      if CompareText(Existing, Expected) = 0 then
        RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'Nagi');
  end;
end;
