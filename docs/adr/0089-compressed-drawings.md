# ADR 0089: Drawings are compressed

- Status: accepted
- Date: 2026-12-23
- Changes point 1 of [ADR 0006](0006-file-formats.md)

## Context

A `.pongo` file was indented JSON: large, and readable in any editor. A binary format like DWG was considered. Measured in kilobytes:

| | 186 objects | 50 thousand objects |
|---|---|---|
| indented JSON | 92 | 35179 |
| JSON without spaces | 32 | 12373 |
| binary (CBOR) | 24 | 7293 |
| compressed JSON | 6 | 4255 |
| compressed CBOR | 5 | 2993 |

## Decision

1. The file is JSON without spaces, compressed with zlib (`qCompress`), after the eight bytes `PONG\r\n\x1a\n`. Nearly all of the gain is in the compression, while the content stays easy to extend and errors still name the path in the JSON.
2. Files without that beginning are read as plain JSON, so older drawings open. They are compressed at the next save.
3. zlib keeps a checksum: a damaged file is refused with a message.
4. `serialize` and `deserialize` still work with indented JSON, for the clipboard, packages and tests.

## Consequences

- Earlier builds of PongoCAD do not open new files.
- Compression is no protection: anybody can unpack the content.
- Differences between two versions of a drawing are not seen in Git.
