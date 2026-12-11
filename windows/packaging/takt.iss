; takt.iss — Inno Setup script for TAKT Windows edition
#ifndef StageDir
  #define StageDir "build/win-stage"
#endif

[Setup]
AppId={{8B841F91-1B85-4D1D-9B1D-6D99C6A5A3C8}
AppName=TAKT
AppVersion=0.1.0
AppPublisher=TAKT
DefaultDirName={localappdata}\Programs\TAKT
DefaultGroupName=TAKT
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=build\win-installer
OutputBaseFilename=takt-0.1.0-windows-setup
SetupIconFile=windows\res\takt.ico
UninstallDisplayIcon={app}\bin\takt.exe
Compression=lzma2/max
SolidCompression=yes
SourceDir=..\..
ChangesEnvironment=yes

[Files]
Source: "{#StageDir}\bin\*"; DestDir: "{app}\bin"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\share\glib-2.0\*"; DestDir: "{app}\share\glib-2.0"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\share\icons\*"; DestDir: "{app}\share\icons"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\share\takt\assets\*"; DestDir: "{app}\share\takt\assets"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\share\takt\packs\*"; DestDir: "{app}\share\takt\packs"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "{#StageDir}\lib\gdk-pixbuf-2.0\*"; DestDir: "{app}\lib\gdk-pixbuf-2.0"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\etc\gtk-4.0\*"; DestDir: "{app}\etc\gtk-4.0"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\TAKT"; Filename: "{app}\bin\takt.exe"; WorkingDir: "{app}\bin"; IconFilename: "{app}\bin\takt.exe"

[InstallDelete]
Type: files; Name: "{autoprograms}\TAKT Settings.lnk"

[Run]
Filename: "{app}\bin\takt.exe"; Description: "Launch TAKT"; Flags: nowait postinstall skipifsilent

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueName: "TAKT"; Flags: dontcreatekey uninsdeletevalue

[Code]
var
  DeleteUserData: Boolean;

procedure StopRunningTakt();
var
  AppCom: string;
  ResultCode: Integer;
begin
  AppCom := ExpandConstant('{app}\bin\takt.com');
  if FileExists(AppCom) then
  begin
    Exec(AppCom, 'ctl quit', ExpandConstant('{app}\bin'), SW_HIDE, ewWaitUntilTerminated, ResultCode);
    Sleep(3000);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  StopRunningTakt();
  Result := '';
end;

procedure AddPathToUserEnvironment();
var
  AppBin: string;
  CurrentPath: string;
begin
  AppBin := ExpandConstant('{app}\bin');
  if not RegQueryStringValue(HKEY_CURRENT_USER, 'Environment', 'Path', CurrentPath) then
    CurrentPath := '';
  if Pos(';' + Uppercase(AppBin) + ';', ';' + Uppercase(CurrentPath) + ';') = 0 then
  begin
    if (Length(CurrentPath) > 0) and (CurrentPath[Length(CurrentPath)] <> ';') then
      CurrentPath := CurrentPath + ';';
    CurrentPath := CurrentPath + AppBin;
    RegWriteExpandStringValue(HKEY_CURRENT_USER, 'Environment', 'Path', CurrentPath);
  end;
end;

procedure RemovePathFromUserEnvironment();
var
  AppBin: string;
  CurrentPath: string;
  NewPath: string;
  P: Integer;
  Part: string;
begin
  AppBin := Uppercase(ExpandConstant('{app}\bin'));
  if RegQueryStringValue(HKEY_CURRENT_USER, 'Environment', 'Path', CurrentPath) then
  begin
    NewPath := '';
    while Length(CurrentPath) > 0 do
    begin
      P := Pos(';', CurrentPath);
      if P > 0 then
      begin
        Part := Copy(CurrentPath, 1, P - 1);
        CurrentPath := Copy(CurrentPath, P + 1, Length(CurrentPath) - P);
      end
      else
      begin
        Part := CurrentPath;
        CurrentPath := '';
      end;
      Part := Trim(Part);
      if (Length(Part) > 0) and (Uppercase(Part) <> AppBin) then
      begin
        if Length(NewPath) > 0 then
          NewPath := NewPath + ';' + Part
        else
          NewPath := Part;
      end;
    end;
    RegWriteExpandStringValue(HKEY_CURRENT_USER, 'Environment', 'Path', NewPath);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
    AddPathToUserEnvironment();
end;

function InitializeUninstall(): Boolean;
var
  Res: Integer;
begin
  StopRunningTakt();
  Res := SuppressibleMsgBox('Also delete your TAKT settings and sound packs (%LOCALAPPDATA%\takt)?',
    mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO);
  DeleteUserData := (Res = IDYES);
  Result := True;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    RemovePathFromUserEnvironment();
    RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Run', 'TAKT');
  end
  else if CurUninstallStep = usPostUninstall then
  begin
    if DeleteUserData then
      DelTree(ExpandConstant('{localappdata}\takt'), True, True, True);
  end;
end;
