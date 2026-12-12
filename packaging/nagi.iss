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
SetupIconFile=..\src\nagi.ico
UninstallDisplayIcon={app}\Nagi.exe
CloseApplications=yes
RestartApplications=no
#ifdef NagiFullChinese
[Languages]
Name: "zhcn"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"
#else
[Messages]
SetupAppTitle=安装
SetupWindowTitle=安装 - %1
UninstallAppTitle=卸载
UninstallAppFullTitle=卸载 %1
InformationTitle=信息
ConfirmTitle=确认
ErrorTitle=错误
ButtonBack=< 上一步(&B)
ButtonNext=下一步(&N) >
ButtonInstall=安装(&I)
ButtonOK=确定
ButtonCancel=取消
ButtonYes=是(&Y)
ButtonNo=否(&N)
ButtonFinish=完成(&F)
ButtonBrowse=浏览(&B)...
ButtonWizardBrowse=浏览(&R)...
WelcomeLabel1=欢迎使用 [name] 安装向导
WelcomeLabel2=即将在您的计算机上安装 [name/ver]。
WizardSelectDir=选择安装位置
SelectDirDesc=选择 Nagi 的安装目录。
SelectDirLabel3=安装程序将把 [name] 安装到以下文件夹。
SelectDirBrowseLabel=点击“下一步”继续。若要选择其他目录，请点击“浏览”。
WizardReady=准备安装
ReadyLabel1=安装程序已准备好安装 [name]。
ReadyLabel2a=点击“安装”继续，或点击“上一步”检查设置。
ReadyLabel2b=点击“安装”继续。
WizardInstalling=正在安装
InstallingLabel=正在安装 [name]，请稍候。
FinishedHeadingLabel=安装完成
FinishedLabelNoIcons=已完成 [name] 的安装。
FinishedLabel=已完成 [name] 的安装。
ClickFinish=点击“完成”退出安装程序。
ClickNext=点击“下一步”继续，或点击“取消”退出。
ExitSetupTitle=退出安装
ExitSetupMessage=安装尚未完成。确定退出？
UninstalledAll=%1 已成功卸载。
ConfirmUninstall=确定要卸载 %1 及其组件吗？
#endif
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
