; What CPack does not add to the installer by itself: files that open in PongoCAD, and the choice of languages.
; HKA is the registry of one user or of everybody, as chosen at the start.

[CustomMessages]
english.LanguagesTitle=Languages of the program
polish.LanguagesTitle=Języki programu
english.LanguagesAbout=Which languages should PongoCAD have?
polish.LanguagesAbout=Jakie języki ma mieć PongoCAD?
english.LanguagesMore=Menus, help and command names are in the language of the program. With several languages you can switch between them in the settings. To change the choice later, run the installer again.
polish.LanguagesMore=W języku programu są menu, pomoc i nazwy poleceń. Gdy wybierzesz kilka języków, przełączysz je w ustawieniach. Żeby później zmienić wybór, uruchom instalator ponownie.
english.LanguagesNone=Choose at least one language.
polish.LanguagesNone=Wybierz co najmniej jeden język.

[INI]
Filename: "{app}\languages.ini"; Section: "languages"; Key: "installed"; String: "{code:InstalledLanguages}"
Filename: "{app}\languages.ini"; Section: "languages"; Key: "first"; String: "{code:FirstLanguage}"

[UninstallDelete]
Type: files; Name: "{app}\languages.ini"

[Registry]
Root: HKA; Subkey: "Software\Classes\.pongo"; ValueType: string; ValueData: "PongoCAD.Drawing"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\PongoCAD.Drawing"; ValueType: string; ValueData: "PongoCAD"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\PongoCAD.Drawing\shell\open\command"; ValueType: string; ValueData: """{app}\PongoCAD.exe"" ""%1"""
; DXF and DWG files stay with the program that opens them now; PongoCAD is only on the list under Open with.
Root: HKA; Subkey: "Software\Classes\.dxf\OpenWithProgids"; ValueType: string; ValueName: "PongoCAD.Drawing"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\.dwg\OpenWithProgids"; ValueType: string; ValueName: "PongoCAD.Drawing"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
