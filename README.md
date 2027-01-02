<div align="center">
    <img src="src/ui/icons/logo/pongocad_256.png"
        title="PongoCAD" alt="PongoCAD logo" width="120" />
    <h1>PongoCAD</h1>
    <p>
        PongoCAD is a user-friendly, free and open-source 2D CAD program for Windows and Linux.
    </p>
</div>

---

[![Version 0.1.0](https://img.shields.io/badge/version-0.1.0-orange.svg)](#project-status)
[![Platform: Windows](https://img.shields.io/badge/platform-Windows-0078D4.svg)](#platforms)
[![Linux: Fedora, Debian, Ubuntu, Arch](https://img.shields.io/badge/Linux-Fedora%20%7C%20Debian%20%7C%20Ubuntu%20%7C%20Arch-FCC624.svg)](#platforms)
[![Languages: English and Polish](https://img.shields.io/badge/languages-English%20%7C%20Polski-3574F0.svg)](#made-to-feel-familiar)
[![License: GPL v3 or later](https://img.shields.io/badge/license-GPL--3.0--or--later-green.svg)](LICENSE)
[![CI](https://github.com/jerzytab/PongoCAD/actions/workflows/ci.yml/badge.svg)](https://github.com/jerzytab/PongoCAD/actions/workflows/ci.yml)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/jerzytab/PongoCAD/badge)](https://scorecard.dev/viewer/?uri=github.com/jerzytab/PongoCAD)
[![OpenSSF Best Practices](https://www.bestpractices.dev/projects/18817/badge)](https://www.bestpractices.dev/projects/18817)
[![OpenSSF Baseline](https://www.bestpractices.dev/projects/18817/baseline)](https://www.bestpractices.dev/projects/18817)

![A flat drawn in PongoCAD: walls, doors, dimensions and a table of rooms](docs/images/pongocad.png)

## Introduction

PongoCAD is for plans, details, diagrams and maps: everything that is drawn flat and to exact
measurements. If you have used AutoCAD, much of it will feel familiar: the commands, their short names
and the command line. If you have not, press <kbd>F1</kbd> and the help will explain the commands
step by step.

There is no account to create and nothing to pay for. Your drawings are ordinary files on your computer.
[What PongoCAD keeps and sends](PRIVACY.md) is described on one page.

The name comes from *Pongo*, the Latin name of the orangutan you can see in the logo.

- [What you can do](#what-you-can-do)
- [Getting PongoCAD](#getting-pongocad)
- [Your first drawing](#your-first-drawing)
- [Project status](#project-status)
- [Help and ideas](#help-and-ideas)
- [For developers](#for-developers)
- [License](#license)

## What you can do

### Draw with precision
- Lines, polylines, circles, arcs, ellipses, splines, hatches and gradients
- Snapping to ends, middles, centers, intersections and tangents
- Lengths and angles typed next to the cursor or in the command line
- Constraints: parallel stays parallel, and a dimension can drive the shape

### Describe the drawing
- Dimensions that can follow the objects they measure, and leaders
- Texts with formatting, and tables with formulas
- Fields that update themselves, such as the area of a room
- Notes pinned to objects, with a photo and a state (to do, in progress, done), and a PDF report of them

### Reuse your work
- Blocks with attributes, adjustable sizes and several looks
- Other drawings, images and pages of PDF files placed as a background, with snapping to the lines of the pages
- A library of symbols, with more to download from the [Marketplace](https://gitea.jerzytab.pl/jerzytab/PongoCAD-Marketplace)

### Print and share
- Sheets with views of the drawing, each in its own scale
- Printing and PDF, also all sheets in one file
- Drawings kept in small `.pongo` files
- Opening and saving **DXF**, to exchange drawings with AutoCAD and other programs, opening and saving **DWG**
- The **coordinate system** of a map, e.g. PL-2000 or PL-1992, and converting a drawing to another one
- **Maps under the drawing** from GeoPackage, SHP, GML and GeoJSON files and whole QGIS projects: snap to them, ask for the data of a plot, and take
  chosen objects into the drawing. Objects of the drawing can be saved as a map for QGIS
- **Maps from the internet** (WMS, WMTS), such as aerial photos and plots from the Polish Geoportal: seen under the drawing and printed with it.
  With WFS plots and buildings come with their data, can be snapped to and taken into the drawing
- **Finding a plot** in Poland by its number, and drawing its outline

### Let the computer do the boring part
- Your own commands in Python (needs Python 3.11 or newer)
- Programs in AutoLISP (`.lsp`) that calculate, ask, draw with `(command ...)`, and read, select and change objects
- Macros: a series of commands under one name and a shortcut, written as you type them
- A script editor in tabs beside the drawings, for AutoLISP and Python, which lists errors while you write
- Many drawings converted or printed to PDF at once from a terminal: `PongoCAD --convert pdf *.dwg`
- The same shape drawn many times turned into one block
- A terminal under the scripts, and the lines changed since the last git commit marked beside the text
- An optional AI chat that can draw for you, with Claude, Gemini, OpenAI or Ollama. It is off until you
  turn it on. Parts of the drawing and the pictures you attach are then sent to the provider you chose.

### Made to feel familiar
- Matching commands suggested beside the objects you select
- Mouse gestures: hold the right button and move to start a command
- A dark interface with panels you can move and dock
- English and Polish, including the names of commands: `LINE` or `LINIA`
- Keyboard shortcuts you can change

## Getting PongoCAD

Download the file for your system from the [releases page](https://github.com/jerzytab/PongoCAD/releases).
You can also [build PongoCAD yourself](docs/BUILDING.md): one command makes the installer or the packages below.

### Platforms

| System | File | Status |
| :--- | :--- | :--- |
| Windows | installer `.exe`, or `.zip` to unpack and run | Supported |
| Fedora 45 | `.rpm` | First version |
| Debian 13, Ubuntu 25.04 or newer | `.deb` | First version |
| Arch Linux | `.pkg.tar.zst` | First version |
| Other Linux, not older than Ubuntu 24.04 | `.AppImage`, runs without installing | First version |

"First version" means that it installs, starts and passes the automatic tests, but nobody has used it daily yet.

### Installing on Linux

Open a terminal in the folder with the file:

```
sudo dnf install ./pongocad-0.1.0-1.fc45.x86_64.rpm         # Fedora
sudo apt install ./pongocad_0.1.0_amd64.deb                 # Debian and Ubuntu
sudo pacman -U ./pongocad-0.1.0-1-x86_64.pkg.tar.zst        # Arch Linux
```

The AppImage only has to be allowed to run:

```
chmod +x PongoCAD-0.1.0-x86_64.AppImage
./PongoCAD-0.1.0-x86_64.AppImage
```

## Your first drawing

Start a new drawing, type these lines in the command line and press <kbd>Enter</kbd> after each:

```
PLINE
0,0
@400,0
@0,300
C
```

You have just drawn a closed triangle, 400 wide and 300 high. A few more commands worth trying:

| Type | To |
| :--- | :--- |
| `L` | draw lines |
| `C` | draw a circle |
| `TR` | trim what sticks out |
| `DLI` | add a dimension |
| `Z` | see the whole drawing |

These are the names in the English version. In the Polish one the first command is `PLINIA`, and `Z` closes
the shape instead of `C`.

## Project status

PongoCAD is at version 0.1.0: it is ready to be tried, but still young, and you may find errors.

- Keep copies of important drawings.
- **DWG** is saved in the format of AutoCAD 2004, without dynamic blocks and constraints. The original of a DWG from another program is kept beside it. Keep your own drawings as `.pongo`.
- PongoCAD is made for 2D; 3D is not planned.

## Help and ideas

Something does not work, or a tool is missing? [Open an issue](https://github.com/jerzytab/PongoCAD/issues)
and say what you did, what happened and what you expected. A small drawing that shows the problem helps a lot.

[How to help](CONTRIBUTING.md), also without writing code. Everybody follows the [code of conduct](CODE_OF_CONDUCT.md).
Please report security problems [privately](SECURITY.md).

## For developers

- [Building the program](docs/BUILDING.md)
- [Repositories of the project](CONTRIBUTING.md#repositories): the primary one is on Gitea, GitHub has a copy
- [Results of the automatic tests](https://github.com/jerzytab/PongoCAD/actions)
- [How the code is organized](docs/architecture.md)
- [Plan of the project](docs/PLAN.md) and [the reasons behind decisions](docs/adr)
- [Files, scripts and services PongoCAD works with](docs/INTERFACES.md)
- [Security](SECURITY.md), [threats](docs/THREATS.md) and [the parts used](docs/DEPENDENCIES.md)
- [Who runs the project](GOVERNANCE.md) and [how releases are made and checked](docs/RELEASING.md)
- [PongoCAD and the Digital Public Goods Standard](docs/DIGITAL_PUBLIC_GOOD.md)
- [Example scripts](docs/skrypty) and [example packages of symbols](docs/paczki)

## License

Copyright © 2026 Krzysztof Łągiewczyk and contributors.

PongoCAD is free software under the [GNU General Public License, version 3 or later](LICENSE). You may use it,
also at work, share it and change it. The licenses of the libraries it uses are in [licenses](licenses/README.md).

PongoCAD is an independent project, not connected with Autodesk. AutoCAD and DWG are trademarks of Autodesk, Inc.
