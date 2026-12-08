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
