# ADR 0154: Objects of maps from the internet

## Status

Accepted. Goes further than [ADR 0153](0153-maps-from-the-internet.md), whose rules about allowed servers, passwords and cookies hold here too.

## Context

Pictures of a map show plots, but give nothing to snap to and no numbers. Offices give the same data as objects by WFS. A layer may have tens of millions of them, and servers give only
a part at once: the national one of plots 1000, without saying that there are more. A plot whose number is known has to be found on the map first; the Polish service ULDK does that.

## Decision

- A layer of WFS is **a layer with objects, as a file is**: it is snapped to, asked for data, taken into the drawing and printed as lines. Everything that works with objects of maps goes
  through one function, which does not care where they are from.
- **Only objects of the place that is looked at are asked for**, once the view rests, with a little room around. The project area limits them too.
- They come in parts of 1000, up to **5000 in one place**. After a full first part one more question tells whether there are more than 5000; if so, the rest is not downloaded, and
  the panel shows a plus beside the number. Counting them all took the national server 12 seconds, and this question takes none.
- They are asked for in the system of the data and moved to that of the drawing by the program, as files are. Answers are read by the reader of GML ([ADR 0152](0152-maps-in-gml.md)).
- Objects are **not saved in the drawing**, only the address is. Whoever wants to keep them takes them into the drawing.
- Plots are found in a window (`MAPPLOT`) that says which server it asks, and does so only when a button is pressed. The found plot becomes an object of the drawing with data, or is
  only shown.

## Consequences

- Without a connection such a layer is empty.
- Zooming to the extents of the drawing leaves these layers out, as they have no known extents of their objects.
- Filters, changing data on the server and services that need signing in are left out.
