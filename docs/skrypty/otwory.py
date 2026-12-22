"""Rząd okręgów na warstwie „Otwory”: przykład polecenia w Pythonie.

Przeciągnij ten plik na okno MicroCAD-a, a potem wpisz OTWORY.
"""

import microcad as mc


@mc.command(
    "OTWORY",
    title="Rząd otworów",
    labels={"count": "Liczba otworów", "spacing": "Rozstaw", "diameter": "Średnica"},
)
def holes(count: int = 5, spacing: float = 20.0, diameter: float = 8.0):
    start = mc.ask_point("Pierwszy otwór")
    layer = mc.layers.ensure("Otwory", color="red")
    for i in range(count):
        mc.add_circle(start + (i * spacing, 0), diameter / 2, layer=layer)
    print(f"Wstawiono otworów: {count}")
