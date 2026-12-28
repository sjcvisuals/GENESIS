; GENESIS Windows installer — big-company Setup.exe wizard
; Built via scripts/package-installer.ps1 (requires Inno Setup 6)

#ifndef StagingDir
  #define StagingDir "..\build\package\staging"
#endif

#ifndef MyAppVersion
  #define MyAppVersion "0.1.1"
#endif

#define MyAppName "GENESIS"
#define MyAppPublisher "SJC Visuals"
#define MyAppURL "https://github.com/sjcvisuals/GENESIS"
#define MyAppExeName "genesis_gltf_viewer.exe"
; PIXERA keeps each version in its own build_* folder; the extension goes into every one found.
#define MaxPixeraBuilds 16

[Setup]
AppId={{A7B3C4D5-E6F7-4890-ABCD-EF1234567890}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={autopf}\GENESIS
DefaultGroupName=GENESIS
DisableProgramGroupPage=yes
DisableWelcomePage=no
AllowNoIcons=yes
OutputDir=..\build\package
OutputBaseFilename=GenesisSetup-{#MyAppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
WizardSizePercent=120
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=..\assets\branding\genesis-editor.ico
UninstallDisplayIcon={code:GetUninstallIcon}
UninstallDisplayName={#MyAppName}
SetupLogging=yes
InfoBeforeFile=WELCOME.txt
VersionInfoVersion={#MyAppVersion}.0
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription={#MyAppName} Setup
VersionInfoProductName={#MyAppName}
VersionInfoProductVersion={#MyAppVersion}
MinVersion=10.0
CloseApplications=yes
RestartApplications=no
UsedUserAreasWarning=no
ShowLanguageDialog=no
; Plain-language wizard copy (overrides Inno defaults)
WizardImageStretch=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
WelcomeLabel1=Welcome to GENESIS Setup
WelcomeLabel2=This will install GENESIS on your computer.%n%nWe recommend closing other apps before continuing. Click Next to get started.
FinishedHeadingLabel=GENESIS is ready
FinishedLabelNoIcons=Setup finished installing GENESIS on your computer.
FinishedLabel=Setup finished installing GENESIS on your computer. You can open it from the Start menu or the desktop shortcut.
ClickFinish=Click Finish to exit Setup.
SelectComponentsLabel2=Choose what to install. Most people can leave Full installation selected.
SelectDirLabel3=Setup will install GENESIS into the following folder. Click Browse if you want a different location.
SelectDirBrowseLabel=Click Next to continue, or Browse to pick another folder.
ReadyLabel1=Setup is ready to install GENESIS.
ReadyLabel2a=Click Install to begin.
PreparingDesc=Setup is preparing to install GENESIS…
StatusExtractFiles=Copying files…
StatusCreateIcons=Creating shortcuts…
StatusCreateDirs=Creating folders…
StatusRegisterFiles=Finishing up…

[Types]
Name: "full"; Description: "Full installation (recommended)"
Name: "playback"; Description: "Playback only"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "editor"; Description: "GENESIS Editor — create and edit scenes"; Types: full custom
Name: "player"; Description: "Playback tools — preview on this computer"; Types: full playback custom
Name: "pixera"; Description: "PIXERA extension — only if you use PIXERA"; Types: full playback custom

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"; Flags: checkedonce
Name: "quicklaunchicon"; Description: "Create a Quick Launch shortcut"; GroupDescription: "Additional shortcuts:"; Flags: unchecked; OnlyBelowVersion: 6.1

[Files]
; Editor
Source: "{#StagingDir}\Editor\*"; DestDir: "{app}\Editor"; Components: editor; Flags: ignoreversion recursesubdirs createallsubdirs
; Player (playback + topology tools)
Source: "{#StagingDir}\Player\*"; DestDir: "{app}\Player"; Components: player; Flags: ignoreversion recursesubdirs createallsubdirs
; PIXERA extension: one entry per possible build folder (see FindPixeraBuilds)
#define PixeraSlot 0
#sub PixeraFilesEntry
Source: "{#StagingDir}\Pixera\*"; DestDir: "{code:GetPixeraExtDir|{#PixeraSlot}}"; Components: pixera; Check: HasPixeraExtDir({#PixeraSlot}); Flags: ignoreversion recursesubdirs createallsubdirs
#endsub
#for {PixeraSlot = 0; PixeraSlot < MaxPixeraBuilds; PixeraSlot++} PixeraFilesEntry
; VC++ redistributable (extracted at install time, removed after)
Source: "{#StagingDir}\redist\vc_redist.x64.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall; Check: VCRedistNeedsInstall

[Icons]
; IconFilename uses the embedded exe icon (IDI_ICON1) once the binaries ship with branding.
Name: "{group}\GENESIS"; Filename: "{app}\Editor\{#MyAppExeName}"; WorkingDir: "{app}\Editor"; IconFilename: "{app}\Editor\{#MyAppExeName}"; IconIndex: 0; Components: editor
Name: "{group}\GENESIS Player"; Filename: "{app}\Player\genesis_player.exe"; WorkingDir: "{app}\Player"; IconFilename: "{app}\Player\genesis_player.exe"; IconIndex: 0; Components: player
Name: "{group}\Uninstall GENESIS"; Filename: "{uninstallexe}"
Name: "{autodesktop}\GENESIS"; Filename: "{app}\Editor\{#MyAppExeName}"; WorkingDir: "{app}\Editor"; IconFilename: "{app}\Editor\{#MyAppExeName}"; IconIndex: 0; Tasks: desktopicon; Components: editor

[Run]
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "Installing required Windows components…"; Flags: waituntilterminated; Check: VCRedistNeedsInstall
Filename: "{app}\Editor\{#MyAppExeName}"; Description: "Open GENESIS now"; Flags: nowait postinstall skipifsilent; Components: editor; WorkingDir: "{app}\Editor"

[Code]
var
  PixeraPage: TInputDirWizardPage;
  PixeraExtDirs: TStringList;
  PixeraExtDirsSource: String;

function GetUninstallIcon(Param: String): String;
begin
  if FileExists(ExpandConstant('{app}\Editor\{#MyAppExeName}')) then
    Result := ExpandConstant('{app}\Editor\{#MyAppExeName}')
  else if FileExists(ExpandConstant('{app}\Player\genesis_player.exe')) then
    Result := ExpandConstant('{app}\Player\genesis_player.exe')
  else
    Result := '';
end;

function VCRedistNeedsInstall: Boolean;
var
  Version: String;
begin
  Result := not RegQueryStringValue(HKLM, 'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64', 'Version', Version);
end;

function IsPixeraBuildName(Dir: String): Boolean;
begin
  Result := Pos('build_', Lowercase(ExtractFileName(RemoveBackslashUnlessRoot(Dir)))) = 1;
end;

{ Adds <Root>\build_*\data\rxExt\ExtGenesis for each PIXERA version under Root. }
procedure AddPixeraBuildsUnder(Root: String; Found: TStringList);
var
  FindRec: TFindRec;
  Build: String;
begin
  if not FindFirst(AddBackslash(Root) + 'build_*', FindRec) then
    Exit;
  try
    repeat
      Build := AddBackslash(Root) + FindRec.Name;
      if (FindRec.Attributes and FILE_ATTRIBUTE_DIRECTORY <> 0) and DirExists(Build + '\data') then
        Found.Add(Build + '\data\rxExt\ExtGenesis');
    until not FindNext(FindRec);
  finally
    FindClose(FindRec);
  end;
end;

{ Folder may be the PIXERA folder, its AV Stumpfl parent, one build_* folder, or a folder inside a build. }
procedure FindPixeraBuilds(Folder: String; Found: TStringList);
var
  Dir, Parent: String;
begin
  Found.Clear;
  Folder := RemoveBackslashUnlessRoot(Trim(Folder));
  if Folder = '' then
    Exit;

  Dir := Folder;
  while True do
  begin
    if IsPixeraBuildName(Dir) and DirExists(Dir + '\data') then
    begin
      Found.Add(Dir + '\data\rxExt\ExtGenesis');
      Exit;
    end;
    Parent := RemoveBackslashUnlessRoot(ExtractFilePath(Dir));
    if (Parent = '') or (CompareText(Parent, Dir) = 0) then
      Break;
    Dir := Parent;
  end;

  AddPixeraBuildsUnder(Folder, Found);
  if Found.Count = 0 then
    AddPixeraBuildsUnder(AddBackslash(Folder) + 'Pixera', Found);
  { Relocated or custom layouts without build_* folders }
  if (Found.Count = 0) and DirExists(AddBackslash(Folder) + 'data\rxExt') then
    Found.Add(AddBackslash(Folder) + 'data\rxExt\ExtGenesis');
end;

{ Resolved from the page value on demand, so silent installs work the same way. }
procedure UpdatePixeraExtDirs;
var
  I: Integer;
begin
  if PixeraExtDirs = nil then
    PixeraExtDirs := TStringList.Create
  else if PixeraExtDirsSource = PixeraPage.Values[0] then
    Exit;
  PixeraExtDirsSource := PixeraPage.Values[0];
  FindPixeraBuilds(PixeraExtDirsSource, PixeraExtDirs);
  for I := 0 to PixeraExtDirs.Count - 1 do
    Log('PIXERA extension target: ' + PixeraExtDirs[I]);
  if PixeraExtDirs.Count > {#MaxPixeraBuilds} then
    Log('More than {#MaxPixeraBuilds} PIXERA builds found; the rest are skipped.');
  if PixeraExtDirs.Count = 0 then
  begin
    Log('No PIXERA build_* folder found in "' + PixeraExtDirsSource + '"; using the GENESIS folder.');
    PixeraExtDirs.Add(ExpandConstant('{app}\PixeraExtension'));
  end;
end;

function HasPixeraBuilds(Folder: String): Boolean;
var
  Found: TStringList;
begin
  Found := TStringList.Create;
  try
    FindPixeraBuilds(Folder, Found);
    Result := Found.Count > 0;
  finally
    Found.Free;
  end;
end;

function DefaultPixeraFolder: String;
var
  Candidates: TStringList;
  I: Integer;
begin
  Result := ExpandConstant('{param:PIXERADIR|}');
  if Result <> '' then
    Exit;
  Candidates := TStringList.Create;
  try
    Candidates.Add(GetPreviousData('PixeraFolder', ''));
    Candidates.Add(ExpandConstant('{commonpf64}\AV Stumpfl\Pixera'));
    Candidates.Add(ExpandConstant('{commonpf32}\AV Stumpfl\Pixera'));
    Candidates.Add(ExpandConstant('{sd}\PIXERA'));
    for I := 0 to Candidates.Count - 1 do
      if HasPixeraBuilds(Candidates[I]) then
      begin
        Result := Candidates[I];
        Exit;
      end;
  finally
    Candidates.Free;
  end;
  { The page rejects an empty path, which would abort a silent install without PIXERA. }
  Result := ExpandConstant('{commonpf64}\AV Stumpfl\Pixera');
end;

procedure InitializeWizard;
begin
  PixeraPage := CreateInputDirPage(wpSelectComponents,
    'PIXERA folder (optional)',
    'Only needed if you selected the PIXERA extension.',
    'Choose the folder where PIXERA is installed. GENESIS adds its extension to every PIXERA version it finds there (the build_... folders). To use only one version, choose that build_... folder.' + #13#10 + #13#10 +
    'If you are not using PIXERA, go Back and turn off the PIXERA extension component.',
    False, '');
  PixeraPage.Add('PIXERA installation folder:');
  PixeraPage.Values[0] := DefaultPixeraFolder;
end;

procedure RegisterPreviousData(PreviousDataKey: Integer);
begin
  if WizardIsComponentSelected('pixera') then
    SetPreviousData(PreviousDataKey, 'PixeraFolder', PixeraPage.Values[0]);
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := False;
  if PageID = PixeraPage.ID then
    Result := not WizardIsComponentSelected('pixera');
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = PixeraPage.ID) and not WizardSilent and not HasPixeraBuilds(PixeraPage.Values[0]) then
  begin
    MsgBox('Setup could not find PIXERA in this folder. Choose the folder that contains your PIXERA version folders, for example:' + #13#10 + #13#10 +
      'C:\Program Files\AV Stumpfl\Pixera' + #13#10 + #13#10 +
      'You can also choose a single version folder such as build_26-1_R_44, or go Back and turn off the PIXERA extension.', mbError, MB_OK);
    Result := False;
  end;
end;

function HasPixeraExtDir(Slot: Integer): Boolean;
begin
  UpdatePixeraExtDirs;
  Result := Slot < PixeraExtDirs.Count;
end;

function GetPixeraExtDir(Param: String): String;
begin
  Result := '';
  if HasPixeraExtDir(StrToInt(Param)) then
    Result := PixeraExtDirs[StrToInt(Param)];
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo, MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
var
  I: Integer;
begin
  Result := MemoDirInfo + NewLine + NewLine + MemoComponentsInfo;
  if WizardIsComponentSelected('pixera') then
  begin
    UpdatePixeraExtDirs;
    Result := Result + NewLine + NewLine + 'PIXERA extension folder:';
    for I := 0 to PixeraExtDirs.Count - 1 do
      if I < {#MaxPixeraBuilds} then
        Result := Result + NewLine + Space + PixeraExtDirs[I];
  end;
  if MemoTasksInfo <> '' then
    Result := Result + NewLine + NewLine + MemoTasksInfo;
end;
