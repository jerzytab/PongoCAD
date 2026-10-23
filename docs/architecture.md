# Architektura OpenCAD2D

## Podział warstwowy i kierunek zależności

```
app
 └─► ui (Qt 6 Widgets)
      ├─► tools (C++23)
      ├─► io_native (Qt 6 Core JSON)
      └─► io_dxf (libdxfrw adapter)
           └─► core_snap / core_index / core_commands
                └─► core_model
                     └─► core_geometry (C++23 STL only)
```

Wszystkie moduły `core_*` oraz `tools` nie posiadają zależności od Qt, co gwarantuje szybkie wykonywanie testów jednostkowych oraz pełną separację logiki domenowej od warstwy prezentacji.

## Kluczowe założenia

1. **Jednostki świata vs. piksele ekranu**:
   - Model przechowuje współrzędne w jednostkach świata (`double`, oś `Y` skierowana w górę).
   - Konwersja do współrzędnych ekranu (piksele, oś `Y` skierowana w dół) odbywa się wyłącznie w `ui::CanvasViewport`.
2. **Modyfikacje stanu przez wzorzec `Command`**:
   - Obiekt `Document` jest modyfikowany wyłącznie za pośrednictwem obiektów implementujących interfejs `Command` (`execute()` / `undo()`), zarządzanych przez `UndoStack`.
3. **Porównywanie liczb zmiennoprzecinkowych**:
   - Bezpośrednie użycie `==` dla `double` jest zabronione; stosujemy `isClose(a, b, eps)` ze stałą `kDefaultEps = 1e-9`.
