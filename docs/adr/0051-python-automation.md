# ADR 0051: Automation in Python

- Status: accepted
- Date: 2026-12-22

## Context

AutoCAD has AutoLISP. MicroCAD should get own commands and scripts: drawing from data, changing many objects at once, lists and
processing many files.

| Language | For | Against |
|---|---|---|
| **Python** | widely known, libraries (Excel, CSV, computing), PyCharm | has to be installed; cannot be isolated safely |
| AutoLISP | ready scripts from AutoCAD | an interpreter and hundreds of functions to write; not a convenient language |
| Lua | small, easy to embed | little known in CAD, few libraries |
| JavaScript (Qt) | already in Qt | no Node libraries, poor debugging tools |

## Decision

1. **Language: Python 3.11 or newer**, the one installed by the user. Including it in the program will be considered together with the
   installer.
2. **A script runs in a separate process** and talks to MicroCAD with JSON messages. A looping script can be stopped, and its crash does
   not take the drawing with it. There is also no need to link the Python library with the MinGW compiler or to watch over matching
   versions. The new API of KiCad works in a similar way. Measured between two processes of Python 3.14: start 51 ms, one call about
   0.04 ms, 100,000 lines in one batch about 0.1 s. This is only the time of exchanging messages.
3. **Every change goes through a `Command`**. A whole script is one UNDO. An error or a stop reverts everything the script managed to
   change.
4. **A new module `automation`** above `core`, `io` and `tools`, without windows, so it can be tested without running the program. The
   window only provides it with questions about a point, a number and a selection of objects.
5. **The Python module `microcad`** is thin, has type hints and English names, as in the code. The protocol has a version number.
6. **Security.** A script can do as much as any program of the user. Therefore:
   - nothing starts by itself from the folder of a drawing or from inside a drawing file;
   - only the user's folder of scripts is loaded without asking;
   - any other script needs consent, and after a change of its contents the program asks again.

7. **Loading.** A `.py` file is dropped on the window or chosen with the SCRIPT command. The program shows which commands the file adds
   and asks: *Install* (a copy in the folder of scripts, available at every start), *Only Now* or *Cancel*. It reads the names of commands
   from the syntax tree, so nothing from the file runs before the consent. A file without a command runs once, right after the consent.
   Exactly the contents consented to are run.
8. **Names.** Built-in commands go first, also in suggestions. The program does not load a script with a taken name and says why.
9. **A script works on a copy of the drawing.** Finished commands reach the real drawing only when the script ends. If the drawing changed
   in the meantime, the changes are not made. For its questions a script has its own tool on the canvas (`ToolKind::Script`): Esc, another
   command or a change of the tab ends it, and the script ends with it.

## Example

```python
import microcad as mc

@mc.command("HOLES", title="Row of holes")
def holes(count: int = 5, spacing: float = 20.0, diameter: float = 8.0):
    start = mc.ask_point("First hole")
    layer = mc.layers.ensure("Holes", color="red")
    for i in range(count):
        mc.add_circle(start + (i * spacing, 0), diameter / 2, layer=layer)
    print(f"Inserted {count} holes")
```

Ready files to try (their texts are in Polish): [otwory.py](../skrypty/otwory.py) makes holes with dimensions and a table,
[tabliczki.py](../skrypty/tabliczki.py) a block with attributes, [arkusz.py](../skrypty/arkusz.py) a sheet and a PDF, and
[folder_pdf.py](../skrypty/folder_pdf.py) works on a folder of drawings.

## Stages

1. **A script from start to finish** (done). Dropping a file, consent, the folder of scripts, own commands with suggestions, questions about a
   point, a number, a text, an option and objects, parameters in the console, reading, adding, changing and deleting objects, layers, one
   UNDO, `print` and errors with a line number, Esc.
2. **A window of parameters** from the signature of the function, instead of questions in the console.
3. **A "Scripts" window**: a list with commands, turning on, deleting, opening in an editor.
4. **The rest of the drawing** (done). Dimensions, blocks with attributes, tables, hatches, sending objects in batches, sheets with viewports,
   PDF and processing many files.
5. **Convenience.** Running from PyCharm on the open drawing and recording actions to Python.
6. **AutoLISP, if needed.** A small interpreter of the most common functions on the same API. To be decided after stage 4, on the basis of
   actual `.lsp` files.

## Sheets and files

- **One place of work at a time.** All functions work on the current drawing and its space. A `with` block changes it:
  `with mc.open_drawing(path):`, `with layout:`, `with mc.model:`. An object of one drawing used in another is an error, because the same
  number means another object there.
- **The window opens, saves and plots files**, and the `automation` module gets ready functions from it (`ScriptFiles`). It still knows
  neither windows nor file formats itself.
- **Drawings opened by a script are invisible** and do not get tabs. Changes stay in the file only after `save()`.
- **UNDO does not cover files.** After an error or Esc the saved files stay, and the program tells how many there are.
- **Protection against loss.** A script can neither save a file open in MicroCAD nor overwrite a DXF file some objects of which could not be read.
- Relative paths are counted from the folder of the open drawing.

## Effects

- Without Python installed the automation does not work, but the rest of the program does.
- The API has to be maintained: existing scripts should not stop working after changes in the program.
- Simple objects (lines, circles, arcs, polylines, points, ellipses, texts) are collected by the library and sent by 1000, or earlier when the
  script asks about something. 20,000 lines in a loop take about 0.45 s in a Debug build (2.4 s one by one). Python checks their values at once,
  so that an error points to the right line of the script.
- Dimensions, blocks, tables and hatches go one by one, because only MicroCAD can check them.
- Dimensions and hatches keep to objects like those added by hand, also when the script changes these objects later.
- A script cannot add leaders, splines, regions and construction lines; it can read, transform and delete them.
