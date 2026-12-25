{ The page with languages. For an installation without windows: /PROGRAMLANGUAGES=pl,en }

var
  LanguagesPage: TInputOptionWizardPage;
  Codes: array of String;

{ `Name` is how the language calls itself. The program knows the same codes, see ProgramSettings.cpp. }
procedure AddLanguage(Code, Name: String);
begin
  SetArrayLength(Codes, GetArrayLength(Codes) + 1);
  Codes[GetArrayLength(Codes) - 1] := Code;
  LanguagesPage.Add(Name);
end;

function CodeOfInstaller: String;
begin
  if ActiveLanguage = 'polish' then
    Result := 'pl'
  else
    Result := 'en';
end;

function InstalledLanguages(Param: String): String;
var
  Index: Integer;
begin
  Result := '';
  for Index := 0 to GetArrayLength(Codes) - 1 do
    if LanguagesPage.Values[Index] then begin
      if Result <> '' then
        Result := Result + ',';
      Result := Result + Codes[Index];
    end;
end;

{ The language of the installer when it was chosen, or else the first chosen one. }
function FirstLanguage(Param: String): String;
begin
  Result := InstalledLanguages('');
  if Pos(',' + CodeOfInstaller + ',', ',' + Result + ',') > 0 then
    Result := CodeOfInstaller
  else if Pos(',', Result) > 0 then
    Result := Copy(Result, 1, Pos(',', Result) - 1);
end;

procedure Choose(Wanted: String);
var
  Index: Integer;
begin
  for Index := 0 to GetArrayLength(Codes) - 1 do
    LanguagesPage.Values[Index] := Pos(',' + Codes[Index] + ',', ',' + Wanted + ',') > 0;
end;

procedure InitializeWizard;
begin
  LanguagesPage := CreateInputOptionPage(wpLicense, CustomMessage('LanguagesTitle'), CustomMessage('LanguagesAbout'),
    CustomMessage('LanguagesMore'), False, True);
  AddLanguage('en', 'English');
  AddLanguage('pl', 'Polski');

  Choose(ExpandConstant('{param:PROGRAMLANGUAGES|}'));
  if InstalledLanguages('') = '' then
    Choose(GetPreviousData('Languages', ''));
  if InstalledLanguages('') = '' then
    Choose(CodeOfInstaller);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := (CurPageID <> LanguagesPage.ID) or (InstalledLanguages('') <> '');
  if not Result then
    MsgBox(CustomMessage('LanguagesNone'), mbInformation, MB_OK);
end;

procedure RegisterPreviousData(PreviousDataKey: Integer);
begin
  SetPreviousData(PreviousDataKey, 'Languages', InstalledLanguages(''));
end;
