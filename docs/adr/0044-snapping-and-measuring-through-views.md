# ADR 0044: Snapping and dimensioning through viewports

- Status: accepted
- Date: 2026-12-22

## Decision

1. On a sheet `SnapEngine` also takes objects of the model from the topmost viewport under the cursor, converted to their
   position on the sheet (`seenThroughView`). It skips layers hidden and frozen in this viewport and points outside its frame
   (except centres of circles). Intersections are also computed between the model and objects of the sheet.
2. A dimension has a `viewFactor`: how many units of the model fit in a unit of the sheet. The commands set it when all
   measured points lie on objects seen in one viewport. Objects of the sheet itself go first and are measured on paper.
3. The link of such a dimension (`Links::through`) remembers the viewport and its last position. The dimension follows the
   object in the model, and then the viewport; after a change of scale the dimension line stays at the same distance on paper.
4. After the viewport or the object is deleted, the dimension stays, with the last factor. It can be corrected in the
   properties ("Measurement factor").
5. DXF stores this like AutoCAD: an own DIMLFAC of the dimension in the DSTYLE data, negative on a sheet. We read dimensions of
   AutoCAD the same way.
6. The native format has version 23, used only when there is such a dimension.

## Limits

- A dimension keeps to one viewport; points in two different ones are measured on paper.
- DIST and MEASUREGEOM on a sheet give lengths on paper.
- Dimensions from AutoCAD files have the right value but do not follow objects.
