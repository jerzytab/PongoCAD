# Contributing to PongoCAD

Thank you for wanting to help. You do not have to write code.

## Without code

- **Report a problem** in [the issues](https://github.com/jerzytab/PongoCAD/issues): what you did, what happened,
  what you expected, and a small drawing that shows it. Remove personal data from the drawing first.
- **Tell how you use PongoCAD**, at school, at work or in your community. It helps to decide what comes next.
- **Share symbols** in the [Marketplace](https://gitea.jerzytab.pl/jerzytab/PongoCAD-Marketplace).
- **Correct texts** of the program or the documents, in English or Polish.

Security problems go [a different way](SECURITY.md).

## With code

1. For anything larger, open an issue first, so that nobody works in vain.
2. [Build the program](docs/BUILDING.md) and read [how the code is organized](docs/architecture.md) and
   [the rules of the project](CLAUDE.md).
3. Make a fork and a branch. Keep one change in one pull request.
4. Add tests and run those related to your change.
5. Decisions that shape the program are written down in [docs/adr](docs/adr).
6. Name commits as in [Conventional Commits](https://www.conventionalcommits.org), such as `fix: ...` or `feat: ...`.

### Signing off

Each commit ends with a line that says you may share it under the license of the project, as the
[Developer Certificate of Origin](https://developercertificate.org) puts it:

```
Signed-off-by: Your Name <your@address>
```

`git commit -s` adds it, and so does *Sign off* in the COMMIT panel of PongoCAD. It is a statement and not a cryptographic signature. To
add it to the last commit, use `git commit --amend -s`. GitHub checks it; commits that only merge branches do not need it.

Only add what you have the right to share. Icons, fonts, patterns, linetypes and drawings taken from AutoCAD or other
closed programs cannot be accepted.

## License of contributions

You keep the copyright to what you add, and you share it under the license of the project,
[GPL-3.0-or-later](LICENSE).

## Who decides

PongoCAD is owned and maintained by Krzysztof Łągiewczyk, who accepts changes and decides on the direction. Reasons are
given in the pull request or the issue. [Roles and access](GOVERNANCE.md) are described apart.

Everybody follows the [code of conduct](CODE_OF_CONDUCT.md).

## Repositories

| Repository | What it holds |
| --- | --- |
| [PongoCAD](https://gitea.jerzytab.pl/jerzytab/PongoCAD) | The program. This is the primary repository |
| [PongoCAD on GitHub](https://github.com/jerzytab/PongoCAD) | A copy made automatically, with the issues, pull requests, automatic tests and releases |
| [PongoCAD-Marketplace](https://gitea.jerzytab.pl/jerzytab/PongoCAD-Marketplace) | Packages of symbols, which the program downloads when asked. Not part of a release |
| [PongoCAD-Website](https://gitea.jerzytab.pl/jerzytab/PongoCAD-Website) | The website. Not part of a release |

Accepted pull requests are merged in the primary repository and come back to GitHub with the next copy.

## Branches

The repository follows git flow:

- `main` holds released versions only, each with a tag such as `v0.1.0`. It takes only commits that
  [passed all the tests](docs/RELEASING.md)
- `development` is where work goes on; send changes here
- `feature/<name>` starts from `development` and returns to it
- `release/<version>` starts from `development` and ends in `main` and `development`
- `hotfix/<version>` starts from `main` and ends in both
