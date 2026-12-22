"""Wszystkie rysunki z folderu do plików PDF.

Przeciągnij ten plik na okno MicroCAD-a, a potem wpisz FOLDERPDF. Pliki PDF
trafią do podfolderu „pdf”. Rysunki zostają bez zmian.
"""

import microcad as mc


@mc.command("FOLDERPDF", title="Folder rysunków do PDF", labels={"black": "Wszystko na czarno"})
def folder_to_pdf(black: bool = True):
    folder = mc.ask_folder("Folder z rysunkami")
    paths = sorted(path for path in folder.iterdir() if path.suffix.lower() in (".mcad", ".dxf"))
    out = folder / "pdf"
    out.mkdir(exist_ok=True)

    done = 0
    for path in paths:
        try:
            with mc.open_drawing(path) as drawing:
                # Każdy arkusz na osobnej stronie, a bez arkuszy cały model.
                drawing.export_pdf(out / f"{path.name}.pdf", monochrome=black)
        except mc.Error as error:
            print(f"Pominięto {error}")
        else:
            done += 1
            print(f"{path.name} ({done} z {len(paths)})")
    print(f"Gotowe: {done} z {len(paths)}, folder {out}")
