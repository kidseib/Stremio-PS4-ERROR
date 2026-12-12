; Prism for Windows - installer script (Inno Setup 6).
;
; Build it with installer/build_installer.ps1, which passes the version, the
; staged files and the output folder in:
;
;   ISCC.exe /DAppVersion=2.0.0 /DStageDir=<stage> /DOutDir=<out> Prism.iss
;
; What the installer does:
;   - normal wizard: welcome, folder (with Browse), install, finish;
;   - the folder defaults to C:\Program Files\Prism, is remembered in the
;     registry and is used again on a reinstall and by the uninstaller;
;   - copies prism.exe, every DLL it needs, the assets folder and the icon;
;   - Start menu shortcut always, desktop shortcut by default (a tick box);
;   - lists itself as "Prism" with its version in Add or remove programs;
;   - installs over an older copy in place.
;
; The person's own data lives in %LOCALAPPDATA%\Prism (session, settings,
; profiles, artwork cache). This script never touches that folder, so an
; uninstall or an update keeps the sign-in and the settings.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef StageDir
  #define StageDir "stage"
#endif
#ifndef OutDir
  #define OutDir "dist"
#endif
; The Prism icon, passed by build_installer.ps1. Setup.exe and both shortcuts
; use it, and prism.exe carries the same icon inside itself.
#ifndef IconFile
  #define IconFile "prism.ico"
#endif

[Setup]
; One fixed AppId per product: this is what makes an update replace the
; installed copy instead of adding a second one.
AppId={{7F1E5C2A-9B44-4E7A-8D6C-3A5B1F0C2D91}
AppName=Prism
AppVersion={#AppVersion}
AppVerName=Prism {#AppVersion}
AppPublisher=Prism
AppPublisherURL=https://github.com/kidseib/Stremio-PS4-ERROR
AppSupportURL=https://github.com/kidseib/Stremio-PS4-ERROR
AppUpdatesURL=https://github.com/kidseib/Stremio-PS4-ERROR/releases
; {commonpf64} is C:\Program Files on every 64-bit Windows, whatever the
; install mode; {autopf} follows the 32-bit Program Files on some machines.
DefaultDirName={commonpf64}\Prism
DefaultGroupName=Prism
DisableProgramGroupPage=yes
AllowNoIcons=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutDir}
OutputBaseFilename=Prism-Setup-{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
SetupIconFile={#IconFile}
UninstallDisplayName=Prism
UninstallDisplayIcon={app}\prism.exe
; Ask a running Prism to close before the files are replaced.
CloseApplications=yes
RestartApplications=no
; The wizard must still offer the folder page with its Browse button.
DisableDirPage=no
DisableWelcomePage=no
VersionInfoVersion={#AppVersion}
VersionInfoProductName=Prism
VersionInfoProductVersion={#AppVersion}
VersionInfoCompany=Prism
VersionInfoDescription=Prism for Windows setup

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: checkedonce

[Files]
Source: "{#StageDir}\prism.exe"; DestDir: "{app}"; Flags: ignoreversion
; Every DLL the build copied next to prism.exe: ANGLE, SDL2/SDL3, FFmpeg and
; their own dependencies. Nothing else has to be installed first.
Source: "{#StageDir}\*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\icon0.png"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#StageDir}\prism.ico"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#StageDir}\assets\*"; DestDir: "{app}\assets"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Prism"; Filename: "{app}\prism.exe"; IconFilename: "{app}\prism.ico"
Name: "{autodesktop}\Prism"; Filename: "{app}\prism.exe"; IconFilename: "{app}\prism.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\prism.exe"; Description: "{cm:LaunchProgram,Prism}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; The program and its DLLs are tracked by the uninstaller and go with it.
; These two only exist if the app or a person wrote into its own folder, and
; they are not the person's data: that is in %LOCALAPPDATA%\Prism and stays.
Type: files; Name: "{app}\prism_windows.log"
Type: dirifempty; Name: "{app}"
