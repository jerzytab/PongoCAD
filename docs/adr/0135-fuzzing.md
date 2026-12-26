# ADR 0135: Fuzzing of the readers of files

## Status

Accepted. Extends [ADR 0134](0134-checks-on-github.md).

## Context

Drawings and packages come from other people. Tests check files that we have thought of, and a damaged one can break the program
in a place that nobody has thought of. `libdxfrw`, which reads DXF, is not ours.

## Decision

- **Three programs of [libFuzzer](https://llvm.org/docs/LibFuzzer.html)** change files at random and watch for crashes, wrong use of
  memory, undefined operations and endless work: `.pongo` drawings, DXF, and packages with patterns, linetypes and shapes.
- **A `.pongo` drawing that opens has to open after saving.** Otherwise the work of the user is lost.
- **They start from samples** in `tests/fuzz/seeds`, made from what our tests read. Without them they would not get past the first
  lines of a file.
- **They run on GitHub**: shortly after a push, longer once a week. They need Clang on Linux, so they are off in an ordinary build.

## Consequences

- What they find gets a test of its own beside the repair.
- A run that finds nothing does not prove that there is nothing.
- `libdxfrw` is not changed: what is wrong there is avoided on our side.
