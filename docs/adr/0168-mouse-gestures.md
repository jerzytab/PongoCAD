# ADR 0168: Mouse gestures

## Status

Accepted.

## Context

While drawing, one hand is on the mouse. Commands started from it need a way to a button and back, and keys have to be known.

## Decision

1. **The right button held and moved to one of eight sides** starts a command when it is let go. Eight sides can still be told apart without looking; shapes drawn with the
   mouse would have to be learned and recognised.
2. **A click stays a click.** Up to 30 pixels from the press the button works as before, so a hand that shakes does not start anything. Coming back to the middle, Esc or
   another button gives the gesture up.
3. **The sides are shown**, with the titles of their commands, as soon as the mouse moves or the button is held for 0.4 s. Nobody has to remember them.
4. **They are on from the start**, as they change nothing in what the right button did. The page "Mouse Gestures" in the settings switches them off and sets what each side
   does: any command, a mode of drawing, a macro or a command of a script, as with the keys ([ADR 0068](0068-keyboard-shortcuts.md)).
5. **A gesture works during a command too**, like a button of a toolbar. It does not begin while a text is edited, a grip or a selection box is held, or a window waits for a
   point.

## Consequences

- Windows sends the request for the menu after the button is let go, Linux at the press. The canvas keeps the one from the press until it is known that there was no gesture.
- UNDO is on the left, so undoing a wrong gesture is a gesture as well.
