# Privacy

This page says what PongoCAD keeps, where, and what it sends. It describes version 0.1.0, and
version 0.2 where it says so, and applies to the program,
its Marketplace and the project's pages on GitHub and Gitea.

**In short:** PongoCAD has no accounts, no advertisements, no statistics and no telemetry. Your drawings stay on your
computer. The program uses the internet only when you open the Marketplace, turn on the AI chat, or click a link,
and from version 0.2 when you send commits to a server or show maps from the internet.

Responsible for the project: Krzysztof Łągiewczyk, Poland. An e-mail address
for questions and requests about your data is being set up. Until then, open an [issue](https://github.com/jerzytab/PongoCAD/issues) that only asks for
contact, without personal details.

## What is kept on your computer

| What | Where (Windows) | How to remove it |
| --- | --- | --- |
| Drawings | where you save them | delete the files |
| Settings, lists of recent and pinned files | registry, `HKEY_CURRENT_USER\Software\PongoCAD` | delete the key |
| Copies for recovery after a failure | `%LOCALAPPDATA%\PongoCAD\PongoCAD\autosave` | removed after saving or closing normally |
| Saved versions of a drawing (from 0.2) | beside the drawing, in a `.pongohistory` file | Delete Version, or delete the file |
| Tiles of maps from the internet (from 0.2), up to 200 MB | `%LOCALAPPDATA%\PongoCAD\PongoCAD\cache\maps` | delete the folder |
| Installed packages and scripts | the same folder, `packages` and `scripts` | uninstall them or delete the files |
| Chats with a model and their pictures | the same folder, `chats` | Delete Chat, or Delete All Chats in the settings |
| API keys for the chat | Windows Credential Manager; on Linux only in memory, until PongoCAD is closed | remove the key in the settings |

None of this reaches the authors of PongoCAD.

A drawing can contain personal data that you put there: the author in its properties, names in a title block, owners
of plots, addresses, photos. PongoCAD does not look for such data and does not add your name by itself. Files are not
encrypted, so protect them and share them as you would any other document.

## What is sent, and when

**Marketplace.** Opening it downloads the list of packages, and installing downloads a file, over HTTPS from
`gitea.jerzytab.pl`. No cookies, identifiers or data about you are added to the request. As with every website, the
server sees your IP address.

**AI chat.** It is off until you turn it on, and everything else works without it. You choose the provider and use your
own key. The provider then gets:

- your questions and the earlier part of the chat,
- a description of the open drawing,
- objects and pictures of the drawing that the model asks for,
- pictures you attach. They are written anew first, so the place and time stored in a photo are not sent.

They go straight from your computer to the provider, not through the authors of PongoCAD. The provider's own privacy
policy applies, and some providers may use what is sent with a free key. Do not send drawings with personal data of
other people unless you are allowed to. With **Ollama** a model can work on your own computer, and then nothing is sent
anywhere; models marked as working on the servers of Ollama are the exception.

**Commits (from 0.2).** With git you can keep drawings in a repository and send commits to a server. Nothing is sent until
you press Send or Commit and Send. The server you have chosen then gets the committed files with all their earlier versions,
the descriptions, and the name and e-mail address of the author. Everyone who can read the repository can read these, and
deleting a file later does not remove it from the earlier commits. Git itself asks for the password; PongoCAD does not
see it.

**Maps from the internet (from 0.2).** When you add a map service, or allow the one of a drawing you got, PongoCAD asks its server
for pictures or objects of the places you look at. The server sees your IP address, these places, and the name and version of the
program. Your drawing is not sent. The program asks before it connects to a server for the first time, and keeps the list of
those you have allowed in its settings (`map/allowedServers`). The privacy policy of the service applies.

**Finding a plot (from 0.2).** When you press Find in the window that finds plots by their numbers, what you typed goes to
`uldk.gugik.gov.pl`, a server of the Polish Head Office of Geodesy and Cartography, which also sees your IP address.

**Links.** A link in a drawing, in the chat or in the menus opens in your browser only after you click it.

**Scripts.** Python scripts can do whatever a program of yours can, also use the internet. PongoCAD asks before it runs
a script that is not from your own folder.

## Pages of the project

To report a problem or propose a change you need an account on GitHub, which handles your data under
[its own privacy statement](https://docs.github.com/site-policy/privacy-policies/github-general-privacy-statement). To
propose something for the Marketplace you need an account on `gitea.jerzytab.pl`. That server keeps your user name,
e-mail address, what you write and technical logs. What you write in issues and pull requests is public. The authors
use this data only to run the project and do not sell it or pass it on.

## Your rights

The project is run from Poland, in the European Union, so the General Data Protection Regulation (GDPR) applies to the
data the authors hold, which is only that from the project's pages. You can ask to see it, correct it, delete it, receive a
copy or limit its use, and you can complain to a supervisory authority, in Poland the President of the Personal Data
Protection Office (UODO).

If you use PongoCAD at work with personal data of others, you or your organization are responsible for that data.

## Children

PongoCAD can be used without giving any data. The authors do not knowingly collect data of children. Providers of AI
models have their own age limits.

## Changes

Changes to this page are kept in the history of the repository.
