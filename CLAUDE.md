# PongoCAD - rules of the project

## Context
- Full plan: docs/PLAN.md. Work only on the current stage.
- A personal project (learning and portfolio), license GPL-3.0-or-later.

## Technology
- C++23, Qt 6 Widgets, CMake + presets, vcpkg, Catch2.
- DXF through libdxfrw, only behind the IDxfReader/IDxfWriter interfaces in src/io/dxf.
- DWG goes through DXF: pongocad-dwg (src/io/dwg, made of LibreDWG), run as a separate process, converts both ways. Only copies are written as DWG (ADR 0148).

## Architecture
- src/core/* does not depend on Qt. STL only.
- Dependencies go only downwards: core -> io/tools -> ui -> app. automation and assistant are below ui.
- Every change of a Document goes through a Command (execute/undo). The UI does not modify the model.
- The model is in world units, Y up. Pixels only in ui.
- Doubles are compared only with isClose() and EPS.
- Expected errors through std::expected, exceptions only for programmer errors.

## Language
- Code, comments, texts in the code, tests and documents are in English.
- Polish texts of the program belong in the dictionary: src/core/text/src/Polish*.cpp (ADR 0067).
- Commands and options are known in the code by their English names; Polish names are in CommandCatalog.cpp.

## Code style
- C++ Core Guidelines. RAII, Rule of Zero, no raw new/delete.
- const, [[nodiscard]], explicit, override by default. Strong types (Angle, EntityId).
- Small functions, readable names. Comments only say "why".
- No singletons and no global state. Dependencies through the constructor.

## Process
- First the test, then the implementation. Tests are in tests/ and mirror src/.
- Before finishing a task: build, clang-format, clang-tidy, ctest (also ASan/UBSan).
- Warnings are errors. Conventional Commits, small commits.
- Write down important architectural decisions as ADRs in docs/adr/.
- Do not add features from outside the current stage. Ask when the plan is ambiguous.
