"""Scripts for MicroCAD.

    import microcad as mc

    @mc.command("OTWORY", title="Rząd otworów")
    def holes(count: int = 5, spacing: float = 20.0, diameter: float = 8.0):
        start = mc.ask_point("Pierwszy otwór")
        for i in range(count):
            mc.add_circle(start + (i * spacing, 0), diameter / 2)

Lengths are in the units of the drawing, angles in degrees counterclockwise,
Y goes up. Everything a script changes is one step to undo; when it ends with
an error or is stopped with Esc, the drawing stays as it was.
"""

from __future__ import annotations

import math
import typing
from collections.abc import Callable, Iterable, Iterator, Sequence

from ._engine import Command as _Command
from ._engine import Error, commands as _commands, host as _host

__all__ = [
    "Entity", "Error", "Layer", "Point", "add_arc", "add_circle", "add_ellipse", "add_line", "add_point",
    "add_polyline", "add_rectangle", "add_text", "ask_choice", "ask_integer", "ask_number", "ask_point",
    "ask_selection", "ask_text", "ask_yes_no", "command", "delete", "entities", "layers", "selection", "update",
]

_COLORS = {
    "red": "#ff0000", "yellow": "#ffff00", "green": "#00ff00", "cyan": "#00ffff", "blue": "#0000ff",
    "magenta": "#ff00ff", "white": "#ffffff", "black": "#000000", "gray": "#808080", "orange": "#ff7f00",
}

Color = typing.Union[str, "tuple[int, int, int]", None]


class Point(typing.NamedTuple("Point", [("x", float), ("y", float)])):
    """A point or a vector; anywhere one is wanted, a pair (x, y) will do."""

    __slots__ = ()

    def __add__(self, other: Sequence[float]) -> Point:  # type: ignore[override]
        return Point(self.x + other[0], self.y + other[1])

    __radd__ = __add__

    def __sub__(self, other: Sequence[float]) -> Point:
        return Point(self.x - other[0], self.y - other[1])

    def __rsub__(self, other: Sequence[float]) -> Point:
        return Point(other[0] - self.x, other[1] - self.y)

    def __mul__(self, factor: float) -> Point:  # type: ignore[override]
        return Point(self.x * factor, self.y * factor)

    __rmul__ = __mul__

    def __truediv__(self, divisor: float) -> Point:
        return Point(self.x / divisor, self.y / divisor)

    def __neg__(self) -> Point:
        return Point(-self.x, -self.y)

    @property
    def length(self) -> float:
        return math.hypot(self.x, self.y)

    @property
    def angle(self) -> float:
        """The direction in degrees, from the X axis."""
        return math.degrees(math.atan2(self.y, self.x))

    def distance_to(self, other: Sequence[float]) -> float:
        return math.hypot(other[0] - self.x, other[1] - self.y)

    def polar(self, distance: float, angle: float) -> Point:
        """The point at this distance and direction from here."""
        return self + (distance * math.cos(math.radians(angle)), distance * math.sin(math.radians(angle)))


def _point(value: Sequence[float]) -> list[float]:
    x, y = value
    return [float(x), float(y)]


def _read_point(pair: Sequence[float]) -> Point:
    return Point(float(pair[0]), float(pair[1]))


def _read(name: str, value: typing.Any) -> typing.Any:
    if name == "points":
        return [_read_point(pair) for pair in value]
    if name in _POINTS:
        return _read_point(value)
    # A whole number comes without its fraction.
    return float(value) if type(value) is int else value


def _color(value: Color) -> str | None:
    if value is None:
        return None
    if isinstance(value, str):
        return _COLORS.get(value.lower(), value)
    red, green, blue = value
    if not all(isinstance(part, int) and 0 <= part <= 255 for part in value):
        raise Error(f"Nieznany kolor: {value}")
    return f"#{red:02x}{green:02x}{blue:02x}"


_POINTS = ("start", "end", "center", "position", "major_axis")
_WRITE: dict[str, Callable[[typing.Any], object]] = {
    "points": lambda points: [_point(p) for p in points],
    **{name: _point for name in _POINTS},
    "color": _color,
    "layer": lambda layer: _layer_name(layer),
}


def _written(values: dict[str, typing.Any]) -> dict[str, object]:
    return {name: _WRITE.get(name, lambda value: value)(value) for name, value in values.items()}


# --- Objects ----------------------------------------------------------------

class Entity:
    """An object of the drawing.

    Its properties depend on `type`: a line has `start` and `end`, a circle
    `center` and `radius`, a polyline `points`, `bulges` and `closed`, a text
    `text`, `position`, `height` and `rotation`. Every one has `layer` and
    `color` (None: by the layer). Setting one changes the drawing.
    """

    __slots__ = ("id", "_values")
    id: int

    def __init__(self, id: int, values: dict[str, typing.Any] | None = None) -> None:
        object.__setattr__(self, "id", id)
        object.__setattr__(self, "_values", values)

    def _read(self) -> dict[str, typing.Any]:
        if self._values is None:
            found = _host.call("entities", ids=[self.id])
            if not found:
                raise Error(f"Tego obiektu nie ma już w rysunku (id {self.id})")
            object.__setattr__(self, "_values", found[0])
        return self._values

    def _forget(self) -> None:
        object.__setattr__(self, "_values", None)

    def __getattr__(self, name: str) -> typing.Any:
        if name.startswith("_"):
            raise AttributeError(name)
        values = self._read()
        if name not in values:
            raise AttributeError(f"Obiekt „{values['type']}” nie ma właściwości „{name}”")
        return _read(name, values[name])

    def __setattr__(self, name: str, value: object) -> None:
        self.update(**{name: value})

    def __eq__(self, other: object) -> bool:
        return isinstance(other, Entity) and other.id == self.id

    def __hash__(self) -> int:
        return hash(self.id)

    def __repr__(self) -> str:
        return f"<{self.type} {self.id}>"

    def update(self, **values: object) -> None:
        """Sets several properties at once."""
        update([self], **values)

    def delete(self) -> None:
        delete([self])

    @property
    def length(self) -> float:
        return self._measured("length")

    @property
    def area(self) -> float:
        return self._measured("area")

    @property
    def bounds(self) -> tuple[Point, Point]:
        """The lower left and the upper right corner."""
        low, high = self._measured("bounds")
        return _read_point(low), _read_point(high)

    def _measured(self, name: str) -> typing.Any:
        values = _host.call("measure", id=self.id)
        if name not in values:
            raise Error(f"Obiekt „{self.type}” nie ma „{name}”")
        return _read(name, values[name])

    def _transformed(self, kind: str, copy: bool, **values: object) -> Entity:
        made = _host.call("transform", ids=[self.id], kind=kind, copy=copy, **values)
        if copy:
            return Entity(made[0])
        self._forget()
        return self

    def move(self, by: Sequence[float]) -> Entity:
        return self._transformed("move", False, by=_point(by))

    def copy(self, by: Sequence[float] = (0, 0)) -> Entity:
        """A copy moved by a vector."""
        return self._transformed("move", True, by=_point(by))

    def rotate(self, about: Sequence[float], angle: float, copy: bool = False) -> Entity:
        return self._transformed("rotate", copy, about=_point(about), angle=angle)

    def scale(self, about: Sequence[float], factor: float, copy: bool = False) -> Entity:
        return self._transformed("scale", copy, about=_point(about), factor=factor)

    def mirror(self, a: Sequence[float], b: Sequence[float], copy: bool = False) -> Entity:
        """Reflected in the line through a and b."""
        return self._transformed("mirror", copy, a=_point(a), b=_point(b))


def entities(type: str | None = None, layer: str | Layer | None = None) -> list[Entity]:
    """The objects of the model or of the sheet shown, all or some of them."""
    found = _host.call("entities", type=type, layer=None if layer is None else _layer_name(layer))
    return [Entity(values["id"], values) for values in found]


def selection() -> list[Entity]:
    """The objects selected when the script was started."""
    return [Entity(values["id"], values) for values in _host.call("entities", ids=_host.selection)]


def update(objects: Iterable[Entity], **values: object) -> None:
    """Sets the same properties of many objects at once."""
    objects = list(objects)
    _host.call("update", ids=[entity.id for entity in objects], set=_written(values))
    for entity in objects:
        entity._forget()


def delete(objects: Iterable[Entity]) -> None:
    objects = list(objects)
    _host.call("remove", ids=[entity.id for entity in objects])
    for entity in objects:
        entity._forget()


def _add(type: str, layer: str | Layer | None, color: Color, **values: object) -> Entity:
    made = {"type": type, **_written(values)}
    if layer is not None:
        made["layer"] = _layer_name(layer)
    if color is not None:
        made["color"] = _color(color)
    return Entity(_host.call("add", objects=[made])[0])


# Without a layer and a colour, the current ones of the drawing.

def add_line(start: Sequence[float], end: Sequence[float], *, layer: str | Layer | None = None, color: Color = None) -> Entity:
    return _add("line", layer, color, start=start, end=end)


def add_circle(center: Sequence[float], radius: float, *, layer: str | Layer | None = None, color: Color = None) -> Entity:
    return _add("circle", layer, color, center=center, radius=radius)


def add_arc(
    center: Sequence[float], radius: float, start_angle: float, end_angle: float,
    *, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """Counterclockwise from start_angle to end_angle."""
    return _add("arc", layer, color, center=center, radius=radius, start_angle=start_angle, end_angle=end_angle)


def add_polyline(
    points: Iterable[Sequence[float]], *, closed: bool = False, bulges: Iterable[float] = (),
    layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """A bulge makes the segment after its point an arc: tan(angle / 4)."""
    return _add("polyline", layer, color, points=points, closed=closed, bulges=list(bulges))


def add_rectangle(
    corner: Sequence[float], width: float, height: float, *, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    x, y = corner
    return add_polyline(
        [(x, y), (x + width, y), (x + width, y + height), (x, y + height)], closed=True, layer=layer, color=color
    )


def add_point(position: Sequence[float], *, layer: str | Layer | None = None, color: Color = None) -> Entity:
    return _add("point", layer, color, position=position)


def add_ellipse(
    center: Sequence[float], major_axis: Sequence[float], ratio: float,
    *, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """major_axis goes from the centre to an end; ratio is minor / major."""
    return _add("ellipse", layer, color, center=center, major_axis=major_axis, ratio=ratio)


def add_text(
    text: object, position: Sequence[float], height: float = 2.5, rotation: float = 0.0,
    *, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    return _add("text", layer, color, text=str(text), position=position, height=height, rotation=rotation)


# --- Layers -----------------------------------------------------------------

class Layer:
    """Has `name`, `color`, `visible`, `frozen`, `locked`, `printed` and `current`."""

    __slots__ = ("name",)
    name: str

    def __init__(self, name: str) -> None:
        object.__setattr__(self, "name", name)

    def __getattr__(self, name: str) -> typing.Any:
        if name.startswith("_"):
            raise AttributeError(name)
        for values in _host.call("layers"):
            if values["name"].casefold() == self.name.casefold():
                if name in values:
                    return values[name]
                raise AttributeError(f"Warstwa nie ma właściwości „{name}”")
        raise Error(f"Nie ma warstwy „{self.name}”")

    def __setattr__(self, name: str, value: object) -> None:
        if name not in ("color", "visible", "frozen", "locked", "printed", "current"):
            raise AttributeError(f"Warstwa nie ma właściwości „{name}”, którą można ustawić")
        _host.call("set_layer", name=self.name, set={name: _color(value) if name == "color" else value})  # type: ignore[arg-type]

    def __repr__(self) -> str:
        return f"<layer {self.name}>"

    def make_current(self) -> None:
        self.current = True


class Layers:
    def __iter__(self) -> Iterator[Layer]:
        return iter([Layer(values["name"]) for values in _host.call("layers")])

    def __len__(self) -> int:
        return len(_host.call("layers"))

    def __contains__(self, name: str) -> bool:
        return any(values["name"].casefold() == name.casefold() for values in _host.call("layers"))

    def __getitem__(self, name: str) -> Layer:
        if name not in self:
            raise Error(f"Nie ma warstwy „{name}”")
        return Layer(name)

    @property
    def current(self) -> Layer:
        return next(Layer(values["name"]) for values in _host.call("layers") if values["current"])

    def ensure(self, name: str, color: Color = None) -> Layer:
        """The layer of this name, made when there is none. One that is there
        keeps its colour."""
        if name not in self:
            _host.call("set_layer", name=name, create=True, set={} if color is None else {"color": _color(color)})
        return Layer(name)


layers = Layers()


def _layer_name(layer: str | Layer) -> str:
    return layer.name if isinstance(layer, Layer) else layer


# --- Questions --------------------------------------------------------------
# Enter takes the default; without one it ends the command, as Esc does.

def _ask(kind: str, prompt: str, default: object = None, shown: str = "", **values: object) -> typing.Any:
    prompt = prompt.strip().removesuffix(":")
    if shown:
        prompt += f" <{shown}>"
    return _host.call("ask", kind=kind, prompt=prompt + ":", default=default, **values)


def _shown(value: float | None) -> str:
    return "" if value is None else f"{value:.10g}"


def ask_point(prompt: str = "Wskaż punkt", *, base: Sequence[float] | None = None) -> Point:
    """A point clicked or typed; with `base` a line is drawn from there."""
    return _read_point(_ask("point", prompt, base=None if base is None else _point(base)))


def ask_number(prompt: str = "Podaj liczbę", *, default: float | None = None) -> float:
    return float(_ask("number", prompt, default, _shown(default)))


def ask_integer(prompt: str = "Podaj liczbę całkowitą", *, default: int | None = None) -> int:
    while True:
        value = ask_number(prompt, default=default)
        if value.is_integer():
            return int(value)
        print("To ma być liczba całkowita.")


def ask_text(prompt: str = "Podaj tekst", *, default: str | None = None) -> str:
    return _ask("text", prompt, default, default or "")


_Choice = typing.TypeVar("_Choice")


def ask_choice(prompt: str, options: Sequence[_Choice], *, default: _Choice | None = None) -> _Choice:
    labels = [str(option) for option in options]
    initials = [label[:1].upper() for label in labels]
    own = len(set(initials)) == len(labels) and all(initial.isalpha() for initial in initials)
    keys = initials if own else [chr(ord("A") + i) for i in range(len(labels))]
    shown = "/".join(f"{label} ({key})" for key, label in zip(keys, labels))
    chosen = _ask(
        "choice", f"{prompt.strip().removesuffix(':')} [{shown}]", None if default is None else options.index(default),
        "" if default is None else str(default), keys=keys, labels=labels,
    )
    return options[chosen]


def ask_yes_no(prompt: str, *, default: bool | None = None) -> bool:
    return ask_choice(prompt, ("Tak", "Nie"), default=None if default is None else "Tak" if default else "Nie") == "Tak"


def ask_selection(prompt: str = "Wybierz obiekty") -> list[Entity]:
    """Objects the user selects. The first question takes those selected before."""
    ids = _ask("objects", prompt)
    return [Entity(values["id"], values) for values in _host.call("entities", ids=ids)]


# --- Commands ---------------------------------------------------------------

_Function = typing.TypeVar("_Function", bound=Callable[..., object])


def command(name: str, *, title: str = "", labels: dict[str, str] | None = None) -> Callable[[_Function], _Function]:
    """Makes a function a command of MicroCAD. It is asked for its parameters
    first, by their types and with their defaults; `labels` are the questions.
    `name` and `title` have to be plain texts: MicroCAD reads them without
    running the file."""

    def register(function: _Function) -> _Function:
        _commands[name.strip().upper()] = _Command(function, labels or {})
        return function

    return register
