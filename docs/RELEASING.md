# Releasing PongoCAD

## Steps

1. **Look at the [security pages](DEPENDENCIES.md#how-they-are-kept-up-to-date)** of the parts used, and at the alerts of CodeQL on GitHub.
   Look through the [threats](THREATS.md) when there is a new way in.
2. **Set the version** in `CMakeLists.txt`, README and the texts that name it, and write the notes in `docs/releases`. They name the
   security problems that were repaired.
3. **Push to `development`** and wait for the tests on GitHub.
4. **Ask for their results.** Only a commit that passed all of them goes to `main`:

   ```
   release.cmd tests
   ```

5. **Make the files** with `make-release.cmd` and `make-release-linux.cmd` ([BUILDING](BUILDING.md#a-version-for-users)) and try them.
6. **Merge `development` into `main`** with a pull request on Gitea, which does not take pushes to `main`, and add a signed tag:

   ```
   git tag -s v0.2.0 -m "PongoCAD 0.2.0"
   ```

7. **Sign the files.** It asks for the password of the key, and makes `SHA256SUMS.txt` and `SHA256SUMS.txt.asc`:

   ```
   release.cmd sign
   ```

8. **Publish the release** on GitHub with the files, both lists and the notes.

## The key

It is made once by the maintainer, on their own computer, with a password:

```
gpg --quick-generate-key "PongoCAD releases" ed25519 sign 3y
```

- The private key never goes to a server, a repository or a message. A copy is kept offline, together with the certificate that
  cancels the key, which GnuPG makes by itself.
- The public key goes to `docs/release-key.asc`, and its fingerprint also to the website, which is a separate place.
- It is renewed before it ends. When it is lost or stolen, it is cancelled, and a new one is announced in both places.

## Checking a release

From version 0.2. You need [GnuPG](https://gnupg.org/download/), the files `SHA256SUMS.txt` and `SHA256SUMS.txt.asc` from the release, and the
public key from this repository:

```
gpg --import release-key.asc
gpg --verify SHA256SUMS.txt.asc SHA256SUMS.txt
```

It should say `Good signature`, with the fingerprint that is given on the website. A warning that the key is not certified is
normal: GnuPG does not know whose it is. Then compare the sum of your file with the list. On Linux:

```
sha256sum --check --ignore-missing SHA256SUMS.txt
```

On Windows, in PowerShell:

```
Get-FileHash PongoCAD-0.2.0-win64.exe
```

Version 0.1.0 has only sums without a signature, in the files `.sha256`.
