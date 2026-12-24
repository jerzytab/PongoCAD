# ADR 0104: The Tools menu and data extraction

## Status

Accepted

## Context

A third of the Tools menu was greyed out: things of AutoCAD that make no sense here, such as Visual LISP, tablets or
license borrowing. Data extraction was missing, though lists of windows or lengths of pipes are what drawings are for.

## Decision

- Gone are: workspaces (also their toolbar and the button in the status bar), tool palettes, DesignCenter, spelling, data
  links, the action recorder, loading applications, VBA, Visual LISP, geographic location, CAD standards, wizards,
  tablets, license borrowing, and entries that repeated others: toolbars and the clean screen are in the View menu.
- `DATAEXTRACTION` is one window in place of a wizard of eight pages. It counts blocks, by attributes and by lengths and
  angles of dynamic ones, or adds up lengths and areas by layers.
- The counting (`tools::extractData()`) returns numbers and roles of columns. The window gives them names and units.
- A list becomes an ordinary table or a CSV file. A comma as the decimal separator of the table style goes with
  semicolons between the fields, as spreadsheets in such countries expect.
- Attributes may come from anybody's drawing, and a spreadsheet runs a text that begins like a formula. Such texts get an
  apostrophe in CSV and a space in a table.

## Consequences

- The list is not tied to the drawing: after changes a new one has to be made.
- Blocks inside blocks do not count, nor do underlays. Lengths and areas are not looked for inside blocks.
- An outline with a hatch in it counts twice in the total of areas; rows for each kind of objects tell them apart.
