"""The other end of the pipe to MicroCAD. Scripts use the microcad package.

One JSON object per line, UTF-8. MicroCAD sends the job; the script sends calls
and waits for the answer to each, then says how it ended.
"""

from __future__ import annotations

import ast
import builtins
import inspect
import io
import json
import os
import re
import sys
import traceback
import types
import typing

PROTOCOL = 1


texts: dict[str, str] = {}  # of the program in its language, when that is not Polish


def say(text: str, *values: object) -> str:
    """A message in the language of MicroCAD, with values for %1, %2..."""
    text = texts.get(text, text)
    return re.sub(r"%([1-9])", lambda place: str(values[int(place[1]) - 1]), text)


class Error(Exception):
    """MicroCAD could not do what the script asked for."""


class Host:
    def __init__(self) -> None:
        self._in: typing.BinaryIO | None = None
        self._out: typing.BinaryIO | None = None
        self.selection: list[int] = []
        self._waiting: list[tuple[object, dict]] = []
        self.drawing = 0 # the number of the drawing worked on; 0 is the one shown
        self.changes = 0 # how many times objects were changed

    def open(self) -> None:
        # The pipe is for the protocol alone: whatever else writes to the
        # standard output, a library in C included, goes to the error output.
        self._in = os.fdopen(os.dup(0), "rb")
        self._out = os.fdopen(os.dup(1), "wb")
        os.dup2(2, 1)
        nothing = os.open(os.devnull, os.O_RDONLY)
        os.dup2(nothing, 0)
        os.close(nothing)

    def send(self, message: dict) -> None:
        assert self._out is not None
        self._out.write(json.dumps(message, ensure_ascii=False, allow_nan=False).encode("utf-8") + b"\n")
        self._out.flush()

    def receive(self) -> dict:
        assert self._in is not None
        line = self._in.readline()
        if not line:
            os._exit(1)  # MicroCAD is gone
        return json.loads(line)

    def call(self, method: str, **params: object) -> typing.Any:
        if self._waiting:
            self.send_added()
        if method in ("update", "remove", "transform"):
            self.changes += 1
        return self._call(method, params)

    # Waiting for an answer to each of thousands of objects takes much longer
    # than sending them, so they go together, before anything else is asked.
    MOST_WAITING = 1000

    def add(self, entity: object, values: dict) -> None:
        """`entity` gets its id when it is needed."""
        if self._out is None:
            raise Error(say("Ten skrypt działa tylko uruchomiony z MicroCAD-a"))
        self._waiting.append((entity, values))
        if len(self._waiting) >= self.MOST_WAITING:
            self.send_added()

    def send_added(self) -> None:
        waiting, self._waiting = self._waiting, []
        if waiting:
            ids = self._call("add", {"objects": [values for _, values in waiting]})
            for (entity, _), id in zip(waiting, ids):
                object.__setattr__(entity, "_id", id)

    def _call(self, method: str, params: dict) -> typing.Any:
        if self._out is None:
            raise Error(say("Ten skrypt działa tylko uruchomiony z MicroCAD-a"))
        try:
            self.send({"call": method, "params": params})
        except (TypeError, ValueError) as error:
            raise Error(say("Nieprawidłowa wartość: %1", error)) from None
        answer = self.receive()
        if "error" in answer:
            raise Error(answer["error"])
        return answer.get("result")


host = Host()


class Console(io.TextIOBase):
    """print() in the command line of MicroCAD, line by line."""

    encoding = "utf-8"

    def __init__(self) -> None:
        self._rest = ""

    def writable(self) -> bool:
        return True

    def write(self, text: str) -> int:
        *lines, self._rest = (self._rest + text).split("\n")
        if lines:
            host.call("print", text="\n".join(lines))
        return len(text)

    def finish(self) -> None:
        if self._rest:
            host.call("print", text=self._rest)
            self._rest = ""


# --- Commands ---------------------------------------------------------------

class Command(typing.NamedTuple):
    function: typing.Callable[..., object]
    labels: dict[str, str]


commands: dict[str, Command] = {}


def find_commands(source: bytes, path: str) -> list[dict[str, str]]:
    """The commands of a file, read from its text: nothing in it is run."""
    tree = ast.parse(source, path)
    modules, names = set(), set()
    for node in ast.walk(tree):
        if isinstance(node, ast.Import):
            modules |= {a.asname or a.name for a in node.names if a.name == "microcad"}
        elif isinstance(node, ast.ImportFrom) and node.module == "microcad":
            names |= {a.asname or a.name for a in node.names if a.name == "command"}

    def is_command(function: ast.expr) -> bool:
        if isinstance(function, ast.Attribute):
            return function.attr == "command" and isinstance(function.value, ast.Name) and function.value.id in modules
        return isinstance(function, ast.Name) and function.id in names

    found = []
    for node in tree.body:
        if not isinstance(node, ast.FunctionDef):
            continue
        for decorator in node.decorator_list:
            if not (isinstance(decorator, ast.Call) and is_command(decorator.func)):
                continue
            values = {k.arg: k.value.value for k in decorator.keywords if isinstance(k.value, ast.Constant)}
            if decorator.args and isinstance(decorator.args[0], ast.Constant):
                values["name"] = decorator.args[0].value
            if isinstance(values.get("name"), str):
                title = values.get("title") or (ast.get_docstring(node) or "").partition("\n")[0]
                found.append({"name": values["name"], "title": str(title)})
    return found


def ask_parameters(command: Command) -> dict[str, object]:
    import microcad as mc

    given: dict[str, object] = {}
    for name, parameter in inspect.signature(command.function, eval_str=True).parameters.items():
        if parameter.kind in (parameter.VAR_POSITIONAL, parameter.VAR_KEYWORD):
            continue
        default = None if parameter.default is parameter.empty else parameter.default
        kind = parameter.annotation
        if kind is parameter.empty:
            kind = str if default is None else type(default)
        label = command.labels.get(name, name.replace("_", " ").capitalize())
        if typing.get_origin(kind) is typing.Literal:
            given[name] = mc.ask_choice(label, typing.get_args(kind), default=default)
        elif kind is bool:
            given[name] = mc.ask_yes_no(label, default=default)
        elif kind is int:
            given[name] = mc.ask_integer(label, default=default)
        elif kind is float:
            given[name] = mc.ask_number(label, default=default)
        elif kind is mc.Point:
            given[name] = mc.ask_point(label)
        elif kind is str:
            given[name] = mc.ask_text(label, default=default)
        else:
            raise Error(say("Parametr „%1” ma typ, o który MicroCAD nie umie zapytać: %2", name, kind))
    return given


# --- Jobs -------------------------------------------------------------------

def describe(error: BaseException, path: str) -> dict:
    """The error in the words of the script: its own line, not ours."""
    line, code = None, None
    if isinstance(error, SyntaxError):
        line, code, message = error.lineno, error.text, say("Błąd składni: %1", error.msg)
        if error.filename != path:
            line, code = None, None
    else:
        message = str(error) if isinstance(error, Error) else f"{type(error).__name__}: {error}"
        for frame in traceback.extract_tb(error.__traceback__):
            if frame.filename == path:
                line, code = frame.lineno, frame.line
    return {"message": message, "line": line, "code": (code or "").strip()}


def scan(files: list[dict]) -> list[dict]:
    out = []
    for file in files:
        try:
            out.append({"commands": find_commands(file["source"].encode("latin-1"), file["path"])})
        except (SyntaxError, ValueError) as error:
            out.append({"commands": [], "error": describe(error, file["path"])})
    return out


def run(job: dict) -> dict:
    path = job["path"]
    host.selection = job["selection"]
    import microcad
    microcad._start(job["drawing"])
    console = Console()
    sys.stdout = console
    builtins.input = lambda prompt="": __import__("microcad").ask_text(str(prompt))
    # At the end, so that a file of the user does not hide a module of Python.
    sys.path.append(os.path.dirname(path))
    sys.argv = [path]
    module = types.ModuleType("__main__")
    module.__file__ = path
    sys.modules["__main__"] = module
    try:
        exec(compile(job["source"].encode("latin-1"), path, "exec"), module.__dict__)
        if job["command"]:
            command = commands.get(job["command"])
            if command is None:
                raise Error(say("W pliku nie ma już polecenia %1", job['command']))
            command.function(**ask_parameters(command))
        host.send_added()
    except SystemExit as error:
        if error.code not in (None, 0):
            return {"failed": {"message": str(error.code), "line": None, "code": ""}}
        host.send_added()
    except BaseException as error:  # noqa: BLE001 - every one ends the script
        console.finish()
        return {"failed": describe(error, path)}
    console.finish()
    return {"done": None}


def main() -> None:
    host.open()
    job = host.receive()
    texts.update(job.get("texts", {}))
    if job["protocol"] != PROTOCOL:
        host.send({"failed": {"message": "Biblioteka microcad nie pasuje do tej wersji MicroCAD-a", "line": None, "code": ""}})
    elif job["job"] == "scan":
        host.send({"done": scan(job["files"])})
    else:
        host.send(run(job))
    # Threads the script left behind do not keep it alive.
    sys.stderr.flush()
    os._exit(0)
