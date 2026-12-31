# ADR 0145: Pages of PDF files under the drawing

## Status

Accepted

## Context

Offices send plans as PDF files. To draw on such a plan one had to turn it into a picture first, which loses its scale and is
blurred when enlarged.

## Decision

- A page of a PDF is a picture (`RasterImage`) with the number of the page. So everything that pictures have works for it:
  FITIMAGE, IMAGECLIP, IMAGEADJUST, the list of references, ETRANSMIT, comparing and printing.
- The page is drawn from the file again for every zoom, only the part that is seen, and so it stays sharp up to
  1200 dots per inch of its paper.
- `PDFATTACH` asks for the page and for the scale it is drawn in. The size of the paper is known, so the objects of the page
  have their real size at once.
- By default the white of the paper is left out. On a dark background the page is turned light, with the same hues, because
  its lines are made for white paper. `TRANSPARENCY` brings the paper back, which suits scans and photos.
- In the model the scale is proposed: the one written on the page, or, when the page at 1:1 would be too small to see, one that
  lets it be seen. A page of A3 is 42 cm wide, and a map in metres shows hundreds of them. The frame of the page goes with the cursor.
- Over a map from the internet the white of the paper is left out also in scans, and pale colours become partly see-through. Over a photo the page
  keeps its dark lines and lies as if on tracing paper, because light lines are lost there.
- Files are read by Qt PDF, which uses PDFium. All that the program knows of it is in `ReadPdf.cpp`, so that another library
  can take its place. The program can also be built without it, as MSYS2 has no package with it. Then drawings with pages open and are
  saved without loss, and the pages are shown as missing.
- In `.pongo` files a page needs schema 65. In DXF it is a PDFUNDERLAY with a PDFDEFINITION, as in AutoCAD. DXF does not say
  how large the page is, so the reader asks the program, which looks into the PDF. When the PDF is missing, the size
  comes from extended data of the application `PONGOCAD_PDF`, and in files of other programs it is that of A4.

## Consequences

- Qt PDF gives only a picture of a page. Snapping to its lines came later, see [ADR 0146](0146-snapping-to-lines-of-pdf-pages.md).
- Files protected with a password cannot be attached.
- In other programs a page is faded by 80% at most and has no brightness. PongoCAD keeps its own values in the extended data.
- A page skewed by a block stretched one way is written to DXF with straight corners when it is exploded.
- On Arch Linux Qt PDF comes only with the whole Qt WebEngine, about 300 MB.
