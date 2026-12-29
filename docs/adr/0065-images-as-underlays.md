# ADR 0065: Images as underlays

## Status

Accepted.

## Context

A map for design purposes, an orthophoto or an old drawing often exists only as a scan. It has to be laid under the drawing at its real scale and drawn over, then plotted and
handed over together with a DXF file. Scans can be large: an A0 sheet at 300 dpi has over 100 million pixels.

## Decision

1. **An image is an object** (`RasterImage` in `EntityGeometry`): a file, a size in pixels, the lower left corner and two sides. Two vectors of sides are enough for scale,
   rotation, mirroring and blocks of different scales in both axes. The drawing keeps only the path, never the pixels.
2. **Position**: from the coordinates in the file next to it (`.tfw`, `.jgw`, `.pgw`, `.wld`), from GeoTIFF fields, or a point, a width and a rotation from the user. FITIMAGE
   moves, rotates and scales an image with two pairs of points, without changing its proportions.
3. **Images lie at the bottom** and are caught only by the frame, so as not to disturb. They go to the locked layer "Podkład". FITIMAGE and IMAGECLIP work nevertheless, like
   XCLIP.
4. **Drawing**: `ImageStore` keeps a reduced overview and an exact cut of what is visible. It reads in the background and has limited memory. Plotting reads at once, at most at
   300 dpi.
5. **Reading files**: on Windows through WIC, because Qt does not know TIFF without an extra plugin, and WIC can load just a cut. On other systems through Qt.
6. **The clip** has coordinates 0–1 of the image, so it survives a change of the file to a more exact scan.
7. **Files**: `.pongo` has schema 33 only with images and also remembers the relative path. DXF has IMAGE, IMAGEDEF and the classes that AutoCAD requires; `DxfImages` adds the
   missing groups.

## Consequences

- A drawing has to be handed over together with its images. A missing file is seen as a frame with the name.
- A locked layer does not fade an image additionally: it has its own fading.
- Monochrome plotting leaves images in colour, like AutoCAD.
- Fitting does not straighten a distorted scan: that needs more points.
- libdxfrw loses the number of the first object of a block. `firstHandlesOfBlocks` fills it in, which also repairs the clip of a reference with which a block starts.
