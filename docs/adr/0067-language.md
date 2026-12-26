# ADR 0067: Language of the program and of commands

## Status

Accepted.

## Context

The program should work in Polish and in English. In AutoCAD the language is chosen at installation, and the Polish version accepts English names only with an underscore.

## Decision

1. **The language is a setting** (Settings → Language) and works from the next start. Both languages are in the program from the beginning; the installer lets the user
   choose which are offered ([ADR 0128](0128-installer.md)).
2. **A command is typed in the language of the program**, as in AutoCAD: in Polish `UTNIJ` or `_TRIM`, in English `TRIM` or `_TRIM`. Shortcuts belong to the language too: `UT` or
   `_TR`. The Polish ones are those of the Polish AutoCAD, and our own where it has none. A name from the other language does not start a command, but the console hints the right
   one. Within one language no name means two commands; a test guards this. Between languages shortcuts repeat (`E` is ELIPSA or ERASE), so a command to repeat is remembered
   under its full name. The code of the program knows commands by English names: `findCommand()` searches in both languages, and `findTypedCommand()` only the way one may type.
3. **Letters of options belong to the language**, because they repeat: `C` is Cofaj (Undo) or Close. `_C` is always English. Tools know only the English letters. `PromptChoices`
   translates the typed letter or word (also without Polish marks) by its place in the square brackets, so a translation must keep the order of options.
4. **Texts in the code are in English**, so that someone who does not know Polish can work on it. The Polish ones are in the dictionary `core::text` (`Polish*.cpp`), without Qt. An
   English text has one Polish translation and the other way round, because the dictionary works both ways: a drawing saved in Polish keeps Polish descriptions, e.g. of linetypes.
   `Message` carries both versions. `msg()` checks the format at compile time and translates texts of the program, but never a `std::string`, because those are names from the drawing.
5. **A test finds a missing translation**: it reads the sources of tools and the messages of the window. Another makes sure that there are no Polish texts in the code, and a third that
   there are no Polish names of commands.
6. **A saved drawing does not depend on the language**: names of layers, blocks and styles stay. Only names given to new things depend on it: `Rysunek1`/`Drawing1`,
   `Warstwa1`/`Layer1`, `Układ1`/`Layout1` and the layers of a new drawing. The layer "Podkład" has a fixed name, because the program recognises underlays by it.
7. **Texts of windows** go through `tl()` and not `tr()` of Qt, because the same dictionary serves the console and the tools without Qt. They must not be kept in global constants,
   because these are made before the language is known. A test opens the windows in both languages and looks for texts of the other one.
8. **Errors of files, packages and scripts** are translated where they arise (`core::text::shown()`, in modules with Qt `said()`), because later they already have names and numbers
   put in. The Python library `pongocad` gets the dictionary together with the task and asks it with `say()`.
9. **Documents and tests are in English.** Most tests run the Polish program, so the Polish commands and texts in them are data and stay.

## Consequences

- Questions of scripts and descriptions of packages stay in the language of their author. Only the default questions of the `pongocad` library and Yes and No are translated.
- Words from the system and from Python (e.g. the reason of a failed save) are in their own language.
