"""Rząd zwymiarowanych otworów z zestawieniem: przykład polecenia w Pythonie.

Przeciągnij ten plik na okno PongoCAD-a, a potem wpisz OTWORY.
"""

import pongocad as pc


@pc.command(
    "OTWORY",
    title="Rząd otworów",
    labels={"count": "Liczba otworów", "spacing": "Rozstaw", "diameter": "Średnica"},
)
def holes(count: int = 5, spacing: float = 20.0, diameter: float = 8.0):
    start = pc.ask_point("Pierwszy otwór")
    layer = pc.layers.ensure("Otwory", color="red")
    circles = [pc.add_circle(start + (i * spacing, 0), diameter / 2, layer=layer) for i in range(count)]
    if not circles:
        return

    below = start - (0, diameter / 2 + 12)
    for left, right in zip(circles, circles[1:]):
        pc.add_linear_dimension(left.center, right.center, below)
    pc.add_diameter_dimension(circles[0], start + (-diameter, diameter))

    rows = [["Nr", "X", "Y"]] + [[i + 1, round(c.center.x, 3), round(c.center.y, 3)] for i, c in enumerate(circles)]
    pc.add_table(rows, below - (0, 12), title="Otwory")
    print(f"Wstawiono otworów: {count}")
