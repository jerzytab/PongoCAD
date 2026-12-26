# ADR 0055: Marketplace on an ordinary Git repository

- Status: accepted
- Date: 2026-12-22

## Context

Packages ([ADR 0052](0052-packages.md)) can be added from the disk. Now they should be available from the program: to browse, download and update. An own
server with accounts and a database is a lot of work and constant maintenance.

## Decision

1. **The Marketplace is a public repository on Gitea**, `jerzytab/PongoCAD-Marketplace`: a folder `packages` with `.pongopack` files and an index,
   `index.json`. The program reads ordinary files, so it needs neither accounts nor an API. A new package is submitted with a pull request, and the owner of
   the repository decides whether to accept it.
2. **The index is made by the script `zrob_spis.py`** of that repository, from the packages alone. It has the description, the names of symbols and scripts,
   the size and the SHA-256 sum of the file. Thanks to the names a symbol can be searched for before a package is downloaded.
3. **The index gives no addresses.** A file always lies in `packages/<identifier>.pongopack`, so a bad entry cannot direct the program to another server.
4. **A downloaded file must agree with the index**: the size, sum, identifier and version. Then it passes the same checks as a file from the disk, and
   scripts need consent ([ADR 0051](0051-python-automation.md)). A damaged entry of the index is skipped, the rest works.
5. **Only https**, without redirects to another server, with a limit of size. The exception is the same computer, for tests.
6. **The program connects to the network only after the Marketplace window is opened.** It sends nothing besides the request for a file itself: no cookies,
   data about the user or the version of the program. This is also why it does not check for updates by itself at the start.
7. **An update is a higher version number from the same author.** A package of another author with the same identifier can be replaced only with a separate
   button.

8. **One window for everything about packages**, laid out like the plugins of QGIS: categories on the left (All, Installed, Not Installed, Updates, Add from
   File), next to them a list and a description. Here packages are installed, updated and uninstalled, also own ones from a file. The Library panel serves only
   to insert symbols. Without the internet the window still shows the installed packages.

## Consequences

- The Qt Network module is added, and the ZIP package of the program contains `Qt6Network.dll` and TLS plugins.
- The checksum protects against a damaged or swapped package file. It does not protect against someone who can change the whole repository, because they will
  change the index too. That would need signatures.
- The author field is plain text. Whether a package is changed by its author is checked by the person who accepts the pull request.
- The address can be changed with the setting `library/marketplace`, for example to a repository of a company.
- There are no ratings, payments, accounts or pictures in the index.
