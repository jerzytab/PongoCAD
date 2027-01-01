# ADR 0163: Merging drawings and scripts

## Status

Accepted. The first step to merging branches; there are no windows for it yet.

## Context

Two people change one drawing, each on a branch of their own. Git merges lines of text. A drawing is text too, but lines merged
without knowing what they mean give two objects with one number, or a file that does not open.

## Decision

- Three versions are compared: the last one in common, mine and theirs. What only one side changed is taken, and what both changed in the same
  way is taken once. What they changed differently is a conflict, with an answer: mine, theirs or, where it makes sense, both.
- Drawings are merged as what their files say, and not as a list of chosen properties, so a property added to the format later is merged too, or asked about,
  and never lost silently. The result is read by the loader of files, with all its checks.
- An object has four parts that are merged on their own: shape, words, look and data. One person may move a door while another changes its colour.
  Data is merged field by field. The order of drawing, hiding and groups are not worth a question: mine is kept.
- Dimensions, hatches and others that follow objects are no conflict when only what they follow was moved. They are counted anew at the end.
- Numbers of new objects, layers and layouts clash, as both sides count on from the same one. Those of theirs are changed, everywhere they are mentioned.
  A number given again after the newest object was removed is recognised by the objects being nothing alike.
- New layers of one name are one layer. Blocks are not merged inside: one of the two is taken. A layer, style or block removed by one side stays when
  the other has used or changed it. Blocks that would contain each other are an error.
- How the drawing was looked at (what is active, the view, the scale shown) is never asked about.
- Scripts are merged line by line. Changes next to each other are a conflict, as such lines are rarely independent. The result keeps the encoding and
  the line ends of mine.

## Consequences

- The program cannot know whether the result makes sense as a design, for instance a wall moved by one and a window added by the other. What came has
  to be shown after merging.
- An object changed beyond recognition right after a number was given again may be taken for a new one. Then both stay, which is easier to put right than
  a loss.
- All of both drawings is held as JSON while merging. 50 thousand objects take a few seconds.
- Other files (PDF, DWG, pictures) are not merged: one of the two has to be chosen.
