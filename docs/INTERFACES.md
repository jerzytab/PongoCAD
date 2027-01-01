# How other programs talk with PongoCAD

Everything that comes from outside is described here, with what PongoCAD does with it. What could go wrong is in the
[assessment of threats](THREATS.md).

## Files

| Format | Opens | Saves | Described in |
| --- | --- | --- | --- |
| `.pongo` drawing | yes | yes | [ADR 0089](adr/0089-compressed-drawings.md): JSON compressed with zlib; the code is `src/io/native` |
| `.pongohistory`, saved versions | yes | yes | [ADR 0141](adr/0141-history-of-a-drawing.md) |
| `.pongopack` package | yes | yes | [ADR 0052](adr/0052-packages.md) |
| DXF | yes | yes | [ADR 0006](adr/0006-file-formats.md) |
| DWG | yes | yes | [ADR 0147](adr/0147-opening-dwg-files.md), [ADR 0148](adr/0148-saving-copies-as-dwg.md) |
| `.lin`, `.pat`, `.shx` | yes | no | [ADR 0069](adr/0069-lin-and-pat-files.md) |
| GeoPackage, SHP, GML, GeoJSON | yes | not GML | [ADR 0150](adr/0150-files-of-maps-under-the-drawing.md), [ADR 0151](adr/0151-exchange-of-maps-with-qgis.md), [ADR 0152](adr/0152-maps-in-gml.md) |
| PDF | as an underlay | yes | [ADR 0145](adr/0145-pdf-underlays.md) |
| Images | as an underlay | no | [ADR 0065](adr/0065-images-as-underlays.md) |
| CSV | no | yes | [ADR 0104](adr/0104-data-extraction.md) |

An older version of PongoCAD refuses a `.pongo` file of a newer format and does not change it. A newer one reads all earlier formats.

## Starting the program

`PongoCAD [file ...]` opens the files given. There are no other options.

## Scripts

- **Python 3.11 or newer**, in a process of its own, with the module `pongocad`: `import pongocad as pc`. Its functions have
  names, types and descriptions in the [module itself](../src/automation/python/pongocad). See [ADR 0051](adr/0051-python-automation.md) and
  the [examples](skrypty).
- **AutoLISP**, inside the program: [ADR 0156](adr/0156-autolisp.md), [ADR 0157](adr/0157-objects-in-autolisp.md).
- **Macros**: lists of commands, [ADR 0159](adr/0159-macros.md).

## Programs that PongoCAD runs

| Program | When | Reference |
| --- | --- | --- |
| `pongocad-dwg`, which comes with it | a DWG file is opened or saved | [ADR 0147](adr/0147-opening-dwg-files.md) |
| Git of the user | history, commits, branches, servers | [ADR 0143](adr/0143-commit-panel.md), [ADR 0161](adr/0161-history-of-the-repository.md) |
| Python of the user | a script runs | [ADR 0051](adr/0051-python-automation.md) |
| The shell of the system | the terminal is opened | [ADR 0160](adr/0160-terminal-under-the-scripts.md) |

## Network

What is sent is described in [PRIVACY](../PRIVACY.md). PongoCAD does not listen for connections.

| Service | Protocol | When |
| --- | --- | --- |
| Marketplace, `gitea.jerzytab.pl` | HTTPS, an index in JSON and package files | its window is opened |
| AI chat: Claude, Gemini, OpenAI | HTTPS, the API of the provider, with the user's key | a question is sent |
| AI chat: Ollama | HTTP, only on the same computer | a question is sent |
| Maps | WMS, WMTS, WFS and tiles, servers allowed by the user | a map is in the drawing |
| Finding a plot, `uldk.gugik.gov.pl` | HTTPS | Find is pressed |
| Servers of Git | HTTPS or SSH, by Git itself | push, get, clone |
