# Security

## Reporting a problem

Please do not describe a security problem in a public issue. An e-mail address for such reports is being set up. Until
then, open an [issue](https://github.com/jerzytab/PongoCAD/issues) that only asks for contact, without
any details. Later say what version you use, what to do to see the problem and what it allows. A file that shows it helps.

You should get an answer within 7 days. When the problem is confirmed, it is fixed on the `main` branch, and you are
named in the description of the change if you wish.

## Supported versions

PongoCAD is at version 0.1.0 and still being built. Only the newest state of the `main` branch is supported.

## How PongoCAD protects you

- **Drawings are only data.** Nothing in a drawing starts by itself. A link opens only after a click.
- **Scripts need your consent**, and again after their contents change. A script can do whatever your other programs can,
  so run only those you trust ([ADR 0051](docs/adr/0051-python-automation.md)).
- **Packages are checked** for size and SHA-256 sum. This finds damaged files, but does not protect against somebody who
  takes over the whole Marketplace ([ADR 0055](docs/adr/0055-marketplace.md)).
- **Git repositories** may come from anybody. Hooks, filters and other programs that a repository names run only after the
  user allows them in that repository. Git handles passwords; the program does not see them.
- **The network** is used over HTTPS, without cookies and without redirects to other servers. A model running on the same
  computer is the exception.
- **API keys** are in Windows Credential Manager, never in settings or drawings
  ([ADR 0083](docs/adr/0083-ai-chat.md)).
- **The AI chat** has tools for drawing only, not for files or scripts. What it draws is a proposal until you accept it
  ([ADR 0085](docs/adr/0085-drawing-from-the-chat.md)).
- **Lists saved as CSV** have texts that look like formulas made harmless ([ADR 0104](docs/adr/0104-data-extraction.md)).

Drawings are compressed, not encrypted.
