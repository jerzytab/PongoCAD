# ADR 0174: Quicker maps from the internet

## Status

Accepted. Changes how [ADR 0153](0153-maps-from-the-internet.md) makes pictures.

## Context

A view was shown only when its last tile had come, so one slow tile held back all the others. Moving the view by more than a few percent asked a WMS server for the whole picture
again, which an office's server may draw for seconds.

## Decision

1. **Tiles are shown as they come**, every 0.2 s, over the stretched old picture. Under a see-through map the old one is cut out where the new one is, or lines would be seen twice.
2. **A moved photo asks only for the strips that are missing**, and joins them to the one it has, on the same pixels. At least 30% of the view must be known already, at the same zoom.
3. **Drawn maps are still asked for whole.** Their numbers and signs would be cut where two pictures meet, and half of the number of a plot is a wrong number.
4. **Tiles are kept unpacked** in memory, up to 64 MB, instead of 48 MB of packed ones. Pictures of WMS are not, as they hardly ever fit another view.
5. **Printing waits for the whole picture**, as before.

Still nothing is downloaded in advance.

## Consequences

- A strip may have been photographed or packed differently, so a faint edge can be seen in a photo. Zooming or reading the map again gives one picture.
- Each step of progress draws the view again. In a drawing that is slow to draw this takes time that could be seen.
