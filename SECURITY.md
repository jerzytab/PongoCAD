# Security

## Reporting a problem

Please do not describe a security problem in a public issue. Use the
[private form on GitHub](https://github.com/jerzytab/PongoCAD/security/advisories/new) instead: only you and the maintainer
see what you write there. It needs a GitHub account. Without one, wait for the e-mail address that is being set up.

Say what version you use, what to do to see the problem and what it allows. A file that shows it helps.

You should get an answer within 7 days. A confirmed problem is fixed as soon as possible, one of medium or higher severity
within 60 days at the latest. The notes of the release name it, and you too if you wish.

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
- **The network** is used over HTTPS and without cookies. There are two exceptions: a model running on the same computer,
  and a map service whose address begins with `http://`. Every server of maps needs your consent first.
- **API keys** are in Windows Credential Manager, never in settings or drawings
  ([ADR 0083](docs/adr/0083-ai-chat.md)).
- **The AI chat** has tools for drawing only, not for files or scripts. What it draws is a proposal until you accept it
  ([ADR 0085](docs/adr/0085-drawing-from-the-chat.md)).
- **Lists saved as CSV** have texts that look like formulas made harmless ([ADR 0104](docs/adr/0104-data-extraction.md)).

Drawings are compressed, not encrypted. What could go wrong and what remains is in the
[assessment of threats](docs/THREATS.md).

## How PongoCAD is checked

- **CodeQL** reads the code after every push and once a week.
- **Fuzzing** feeds the readers of files with damaged data after every push, and longer once a week
  ([ADR 0135](docs/adr/0135-fuzzing.md)).
- **The tests** also run with AddressSanitizer, UndefinedBehaviorSanitizer and the assertions of the standard library.
- **Warnings of the compiler** are errors.

What these find is repaired before the next release ([ADR 0134](docs/adr/0134-checks-on-github.md)).
