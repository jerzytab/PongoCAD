"""Tabliczki z kolejnymi numerami: przykład bloku z atrybutami.

Przeciągnij ten plik na okno MicroCAD-a, a potem wpisz TABLICZKI. Blok
„Tabliczka” powstaje za pierwszym razem; możesz go potem zmienić po swojemu.
"""

import microcad as mc

WIDTH, HEIGHT = 60.0, 20.0


def make_block():
    frame = mc.add_rectangle((0, 0), WIDTH, HEIGHT)
    stripe = mc.add_rectangle((0, 0), 6, HEIGHT)
    fill = mc.add_hatch(stripe, "SOLID", color="gray")
    number = mc.add_attribute("NUMER", (10, 11), height=5, default="1")
    name = mc.add_attribute("NAZWA", (10, 4), height=3, default="Pomieszczenie")
    mc.define_block("Tabliczka", [frame, stripe, fill, number, name])


@mc.command("TABLICZKI", title="Tabliczki z numerami", labels={"count": "Liczba tabliczek", "columns": "W rzędzie"})
def plates(count: int = 12, columns: int = 4):
    corner = mc.ask_point("Lewy górny róg")
    if all(block.name != "Tabliczka" for block in mc.blocks()):
        make_block()
    # Numery i nazwy mogą też pochodzić z pliku: patrz moduły csv i openpyxl.
    for i in range(count):
        row, column = divmod(i, max(columns, 1))
        place = corner + (column * (WIDTH + 5), -HEIGHT - row * (HEIGHT + 5))
        mc.insert_block("Tabliczka", place, attributes={"NUMER": f"{i + 1:03}", "NAZWA": f"Pokój {i + 1}"})
    print(f"Wstawiono tabliczek: {count}")
