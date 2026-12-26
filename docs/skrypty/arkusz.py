"""Arkusz z rzutnią, ramką i tabliczką, zapisany też do PDF.

Przeciągnij ten plik na okno PongoCAD-a, a potem wpisz ARKUSZ.
"""

import datetime
import typing

import pongocad as pc


@pc.command("ARKUSZ", title="Arkusz z ramką i PDF", labels={"paper": "Papier", "title": "Tytuł", "pdf": "Zapisać PDF"})
def sheet(paper: typing.Literal["A4", "A3", "A2", "A1"] = "A3", title: str = "Rzut", pdf: bool = True):
    with pc.model:
        if not pc.entities():
            raise pc.Error("Rysunek jest pusty: nie ma czego pokazać na arkuszu")
    layout = pc.add_layout(paper=paper, view=False)
    with layout:
        low, high = layout.printable
        pc.add_rectangle(low, high.x - low.x, high.y - low.y)
        view = pc.add_view(low + (5, 25), high.x - low.x - 10, high.y - low.y - 30)

        scale = f"1:{1 / view.view_scale:g}" if view.view_scale < 1 else f"{view.view_scale:g}:1"
        rows = [["Tytuł", "Skala", "Data"], [title, scale, datetime.date.today().isoformat()]]
        plate = pc.add_table(rows, (low.x, low.y + 20), column_widths=[90, 30, 40])
        # Dosuń tabliczkę do prawego dolnego rogu ramki.
        first, last = plate.bounds
        plate.move((high.x - last.x, low.y - first.y))

    if pdf:
        path = pc.ask_save_file("Zapisz PDF", name=f"{title}.pdf", filter="Dokument PDF (*.pdf)")
        pc.drawing().export_pdf(path, layout)
        print(f"Zapisano: {path}")
