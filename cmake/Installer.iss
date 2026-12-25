; What CPack does not add to the installer by itself: files that open in MicroCAD.
; HKA is the registry of one user or of everybody, as chosen at the start.

[Registry]
Root: HKA; Subkey: "Software\Classes\.mcad"; ValueType: string; ValueData: "MicroCAD.Drawing"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\MicroCAD.Drawing"; ValueType: string; ValueData: "MicroCAD"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\MicroCAD.Drawing\shell\open\command"; ValueType: string; ValueData: """{app}\MicroCAD.exe"" ""%1"""
; DXF files stay with the program that opens them now; MicroCAD is only on the list under Open with.
Root: HKA; Subkey: "Software\Classes\.dxf\OpenWithProgids"; ValueType: string; ValueName: "MicroCAD.Drawing"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
