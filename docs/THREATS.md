# Assessment of threats

What could go wrong with the security of PongoCAD, what stands against it, and what remains. It is looked through before every
release that adds a new way in, such as a format, a service or a kind of scripts. Last time: 2027-01-01, before version 0.2.

## What is protected

- the computer and the files of the user, from code that they did not want to run,
- the drawings, from being lost, damaged or sent without the user knowing,
- keys of the AI chat and passwords to servers,
- the releases, from being replaced by somebody.

## Whom we do not trust

Authors of files, packages, scripts and repositories that the user gets, the servers that the program connects to, the answers of an AI
model, and everybody between the user and a server. We do trust the user, their system, and the programs they have installed: Git,
Python and the shell. Somebody who already controls the account of the user is out of scope.

## Where trust ends

```
files, packages ──► readers of files ──► drawing ──► screen, printer, files
scripts ──(consent)──► process of Python, interpreter of AutoLISP ──► drawing
repository ──(consent for its programs)──► Git of the user
servers of maps ──(consent for the server)──► readers ──► pictures and objects under the drawing
Marketplace ──(sum from the index)──► package ──► as any other package
AI model ──(tools for drawing only)──► proposal ──(the user accepts)──► drawing
```

## Threats

From the most to the least important, by how likely they are and how much they could do.

| Threat | What stands against it | What remains |
| --- | --- | --- |
| **A damaged or malicious file** breaks the memory of the program and runs code | Checks of sizes and numbers, modern C++, [fuzzing](adr/0135-fuzzing.md), sanitizers, CodeQL. DWG is read by a process of its own, which cannot break the program, and is stopped when it takes too long | DXF is read by libdxfrw, in C++ that is not ours. The process that reads DWG has the same rights as the user |
| **A script does harm** | Nothing in a drawing runs by itself. A script runs after consent, asked again when its contents change | A script that was allowed can do whatever the user can. There is no sandbox |
| **A repository runs its own programs** through hooks, filters or settings of Git | They are found and turned off, or run after consent for that repository | New settings of Git may appear that we do not know yet |
| **A release is replaced** or made from other code | HTTPS, a public repository, from version 0.2 a signed list of sums ([how to check it](RELEASING.md#checking-a-release)) | The installer itself is not signed, so Windows warns about it. Builds cannot be repeated bit for bit |
| **The account of the maintainer is taken over** | A second factor at login, a protected branch `main`, the signing key kept outside the servers | One person has all the access ([who](../GOVERNANCE.md)) |
| **A package of the Marketplace does harm** | Packages are accepted by hand, sizes and sums are checked, scripts need consent | The index is not signed, so the sum does not protect from somebody who controls the Marketplace |
| **A used library has a known hole** | Pinned versions with sums, a look at its security page before every release ([how](DEPENDENCIES.md)) | It depends on the maintainer remembering |
| **A key or a password leaks** | Keys of the chat are in Windows Credential Manager, never in drawings. Git asks for passwords itself. Addresses of maps with a password are refused | On Linux a key is only in memory |
| **The AI model is misled** by a text in a drawing or a picture | It has tools for drawing only, no files, scripts or network, and what it draws waits for the user | It can still draw or say something wrong |
| **Data is sent without the user knowing** | The chat is off at first, servers of maps need consent, links open after a click ([PRIVACY](../PRIVACY.md)) | A map service sees which places are looked at. One with an `http://` address is not encrypted |
| **A file is so large** that the program stops answering | Limits of sizes and time, work in the background | Some large files still take long |
| **A table opened in a spreadsheet runs a formula** | Texts that look like formulas are made harmless in CSV | |

## Principles

- **The safe answer is the first one.** Scripts, servers, programs of repositories and the chat are off until the user allows them.
- **As little as needed.** The chat gets a few tools, checks on GitHub may only read, packages are only data.
- **Every time and not once.** A script is checked by its contents, so a changed one is a new one.
- **Simple and open.** The code, the formats and the reasons are public, and nothing relies on being secret.
- **What comes from outside is checked** when it is read, before it reaches the drawing.

Do you see something that is missing? Tell us [privately](../SECURITY.md).
