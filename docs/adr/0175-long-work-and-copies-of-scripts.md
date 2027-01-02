# ADR 0175: Long work in the background, and copies of scripts

## Status

Accepted.

## Context

The window did not answer while a large DWG was converted, and the conversion was given up after two minutes. Scripts had no automatic copies, unlike drawings.

## Decision

1. **DWG files, and others over 20 MB, are opened in another thread.** So is saving a DWG. After 0.4 s a window shows the step and a button to cancel. It has no percentage, as LibreDWG tells
   none. The rest of the program waits: a drawing that changes while it is being saved would need answers that nobody asked for.
2. **The work owns all it uses**, a copy of the drawing too. So cancelling takes effect at once, and what cannot be stopped ends by itself and is thrown away.
3. **Cancelling and writing exclude each other** (`LongWork::mayWrite()`). Until then the file of the user is untouched; after it the writing is finished.
4. **With a button to cancel there is no time limit.** Without one, as in `--convert`, it stays two minutes.
5. **A script is copied 3 s after it changes**, in the folder of the copies of drawings and by the same rules of which window a copy belongs to. The copy also holds the path, the encoding and the
   file as it was read, so that saving after a failure still notices a file changed by another program. No copies are made when they are turned off in the settings.

## Consequences

- Saving a DWG needs memory for one more copy of the drawing.
- Still in the thread of the window: a small drawing that attaches a large DWG, files read again after git has changed them, and files that scripts open.
