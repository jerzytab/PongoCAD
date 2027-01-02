# ADR 0153: Maps from the internet

## Status

Accepted. How pictures are made was changed by [ADR 0174](0174-quicker-maps-from-the-internet.md).

## Context

Aerial photos and maps of plots are given by offices as services: WMS draws a picture of any place, WMTS gives ready tiles. Until now PongoCAD used the
internet only for the Marketplace, the AI chat and links. A drawing that connects by itself would tell a stranger's server who opens it, and where they look.

## Decision

- A service is **a layer of the map, as files are**: an address, a layer and a style, saved with the drawing in both formats. It is seen and printed, but gives nothing to snap to
  or to take over. It can be faded.
- **Nothing is connected before the user allows the server.** Adding a service allows it, and a drawing with others asks. The list of allowed servers is a setting of the
  program and is not written in drawings.
- Addresses with a password are refused, as everybody who gets the drawing would see it. No cookies are kept, and requests carry only the name and version of the program.
- What services say about themselves is read by our own code in `io_geo`, which also makes the addresses of pictures and tiles. It connects to nothing and is tested and fuzzed without a
  network. Downloading is in `MapServiceStore`.
- **A picture is asked for once the view rests**, one for each view. Until it comes, the old one is stretched. It has at most 16 million pixels, and up to 300 tiles.
- When the service does not know the system of the drawing, the picture is turned to it by the program, point by point every 16 pixels.
- Tiles are kept on the disk as long as their server allows, up to 200 MB. Nothing is downloaded in advance.
- Printing waits for the maps, at 200 dots per inch, so that signs of the map keep a size that can be read. A map that does not come is told about.
- The name of the owner is drawn in the corner when the service gives it, as OpenStreetMap requires.
- In WMTS the order of the axes is that of the standard, not guessed as in GML: the corner of a set of tiles often lies far from where the system is used.
- Dark lines of maps are turned to light ones on a dark background, as on pages of PDF. Photos keep their colours: those that the
  service marks as opaque, and those in which no colour comes back often, as many services do not mark theirs.

## Consequences

- Services that need signing in cannot be used.
- Asking a WMS for the data of an object (GetFeatureInfo) and legends are left out.
- The dimension of time takes the value that the service proposes.
- Services of a QGIS project are added with its files.
