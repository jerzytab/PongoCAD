# ADR 0130: The name PongoCAD

## Status

Accepted

## Context

The program was called MicroCAD. Autodesk used this name for the program that became AutoCAD, a company has it, and an open
CAD language called µcad is read the same way and has the same command. A released program is hard to rename, so it was done
before the first release.

## Decision

- **PongoCAD**, from *Pongo*, the genus of orangutans. No program or package of this name was found. LutraCAD, LutrisCAD and
  LutroCAD were given up: they belong to others or are one letter from a program for orthopaedics.
- **The name is the same everywhere**: the program `pongocad`, the namespace, the Python module `pongocad` (`pc` in examples).
- **Drawings are `.pongo` and packages `.pongopack`.** `.mcpack` was also taken by add-ons of a game.
- **Drawings of MicroCAD still open**: `.mcad` files, and in DXF files the data that only we write. They are saved with the
  new name inside. Packages do not: there were two, made again.
- **The installer has a new `AppId`**, so PongoCAD is a program of its own and not a newer MicroCAD.

## Consequences

- Settings, chats, packages and API keys of MicroCAD are not taken over.
- Older texts and decisions speak of PongoCAD, also about the time before it had this name.
