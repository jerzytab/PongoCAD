# PongoCAD as a digital public good

This page shows how PongoCAD relates to the [Digital Public Goods Standard](https://digitalpublicgoods.net/standard),
version 1.1.7. PongoCAD **is not a recognized digital public good**: this is our own assessment, made in December 2026.
What is still missing is at the end.

## 1. Relevance to the Sustainable Development Goals

Plans of homes, schools, roads and plots of land are made in CAD programs. The usual ones need a paid subscription, which
is out of reach for many schools, small communities, organizations and people who are only learning. PongoCAD is a free
program for 2D drawing that works offline, without an account, and uses commands known from the common tools.

| Goal and target | How PongoCAD is meant to help |
| --- | --- |
| **SDG 4 Quality Education, 4.4**: more young people and adults with technical and vocational skills | Technical drawing can be learned and taught at no cost, at school and at home. The names and order of commands are close to those used at work, so the skill carries over. Help with steps and examples is in the program, in English and Polish. |
| **SDG 11 Sustainable Cities and Communities, 11.3**: planning of settlements that people can take part in | Plans and large-scale maps can be made, opened and corrected without buying a license. Free packages have the signs of the Polish base map (BDOT500). DXF lets offices and residents work on the same plan with different programs. |

**Who uses it:** students and teachers, draughtspeople, small design and surveying offices, local communities and
people planning their own home. **Who gains:** also those for whom the plans are made.

These are the aims of the project. There are no measured results yet.

## 2. Open license

The program is under [GPL-3.0-or-later](../LICENSE), approved by the Open Source Initiative. The parts it uses are listed
with their licenses in [licenses](../licenses/README.md). Each package in the Marketplace states its own license.

## 3. Ownership

PongoCAD is owned by Krzysztof Łągiewczyk, Poland, a private person. Contributors keep the copyright to their parts and
share them under the same license ([CONTRIBUTING](../CONTRIBUTING.md)).

## 4. Platform independence

| Needed | License |
| --- | --- |
| Qt 6 | LGPL-3.0 |
| libdxfrw | GPL-2.0-or-later |
| LibreDWG | GPL-3.0-or-later |
| PROJ | MIT |
| SQLite | public domain |
| GCC and its libraries, CMake, Ninja, Catch2 (to build and test) | open source |

No closed library or service is needed. The core does not depend on Qt, and the code of Windows is kept to a few places,
such as the store of API keys.

Optional parts: Python 3.11 or newer runs scripts and is open source. The AI chat can use Claude, Gemini or OpenAI, which
are closed services, or Ollama, which is open source and can run open models on the user's computer. The chat is off by
default, and no other function depends on it.

**Today PongoCAD is used on Windows.** A package for Fedora is built and passes the tests, but nobody has worked with it yet.

## 5. Documentation

- For users: [README](../README.md) and the help in the program (F1), with every command described
- For developers: [building](BUILDING.md), [architecture](architecture.md), [plan](PLAN.md),
  [decisions](adr), [contributing](../CONTRIBUTING.md)
- For authors of scripts and packages: [examples of scripts](skrypty), [examples of packages](paczki)

## 6. Getting data out

Everything in a drawing belongs to the user and can leave the program in open or publicly described formats:

- **DXF**, both ways: the exchange format of CAD programs, with a public specification
- **PONGO**, the format of PongoCAD: JSON compressed with zlib, after a beginning of eight bytes and a length of four
  ([ADR 0089](adr/0089-compressed-drawings.md)); the code that reads it is open
- **PDF**, for sheets
- **CSV**, for lists of blocks, lengths and areas ([ADR 0104](adr/0104-data-extraction.md))
- **Python**, for reading and writing objects from scripts ([ADR 0051](adr/0051-python-automation.md))

## 7. Privacy and law

The [privacy page](../PRIVACY.md) says what is kept and sent. It was written with the GDPR in mind. No lawyer has
reviewed it.

## 8. Standards and good practices

- **Open standards:** JSON, PDF, CSV, SVG (icons), UTF-8, HTTPS, SHA-256, C++23 (ISO/IEC 14882). DXF is a publicly
  described format of Autodesk, not a standard of an independent body.
- **Good practices:** public source code and history, automatic tests, warnings treated as errors, recorded
  [architecture decisions](adr), Conventional Commits, semantic versioning, consent before running scripts, data kept on
  the user's computer.

Accessibility has not been assessed against WCAG or a similar standard.

## 9. Do no harm

- **A. Personal data.** The program collects none. Drawings may contain data that the user puts there; they are kept on the
  user's computer. See [privacy](../PRIVACY.md) and [security](../SECURITY.md).
- **B. Content.** Drawings are not published anywhere by the program. The Marketplace shares packages of symbols and
  scripts. Each is read by the owner before it is accepted, and can be reported and removed, as described in
  [its rules](https://gitea.jerzytab.pl/jerzytab/PongoCAD-Marketplace/src/branch/main/CONTENT_POLICY.md).
- **C. People.** Users do not meet inside the program. Contributors do in issues and pull requests, where the
  [code of conduct](../CODE_OF_CONDUCT.md) applies, also with rules for the safety of younger people.

The AI chat can be wrong. What it draws is shown as a proposal, and the user decides whether to take it.

## What is still missing

1. A ready version to download, so that people who do not build programs can use it.
2. PongoCAD used on Linux by people. The [package for Fedora](BUILDING.md#a-package-for-fedora) was tried only on a virtual screen.
3. Tests that run by themselves after every change on the server.
4. Real use to show for goals 4 and 11: a class, a surveying office or a community, with a public description.
5. A check of accessibility: the keyboard, contrast and screen readers.
6. An e-mail address for private reports about security, privacy and behaviour.
