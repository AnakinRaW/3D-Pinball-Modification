"""Embeds the host views' layout files, the built-in games' slides and the host's light shows in
the firmware.

Every firmware/src/resources/templates/*.yml, firmware/src/resources/games/<id>/templates/*.yml,
firmware/src/resources/views/**/*.yml and firmware/src/resources/games/<id>/slides/*.yml goes
unchanged into firmware/src/host/views/view-layouts.h as a raw string with its name, its path on
the card, its size and what it holds. The host reads them at its start. Every
firmware/src/resources/lights/*.lights goes the same way into firmware/src/host/host-shows.h, which
the host reads when it starts a show. Git ignores both headers. A header is written only where its
content changed, so a build compiles nothing again.

    python firmware/tools/view-layouts.py
"""
import sys
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LAYOUTS = ROOT / "firmware" / "src" / "resources" / "views"
TEMPLATES = ROOT / "firmware" / "src" / "resources" / "templates"
GAMES = ROOT / "firmware" / "src" / "resources" / "games"
GENERATED = ROOT / "firmware" / "src" / "host" / "views" / "view-layouts.h"
SHOWS = ROOT / "firmware" / "src" / "resources" / "lights"
SHOWS_GENERATED = ROOT / "firmware" / "src" / "host" / "host-shows.h"
DELIMITER = "yaml"   # the raw strings' delimiter, which no file may hold as )yaml"


class LayoutError(Exception):
    pass


HOST = "SlideReader::Format::HOST"
SLIDE = "SlideReader::Format::SLIDE"
TEMPLATE = "SlideReader::Format::TEMPLATE"


def files():
    """Gets each file with its name, its path on the card and its format.

    The templates come first, since a slide takes copies of their widgets: the firmware's, then the
    games'. The views follow in the order of their names, then the games' slides in the order of
    the games and of their names. A template is called "templates/<name>", a game's
    "<id>/templates/<name>". A view's file stands in the folder of its view's group, such as
    in-game/toast-view.yml, and keeps that folder on the card. Its name is the file's name alone,
    so no two views' files may share one. A slide's name joins its game's id and the file's name,
    such as "free-play/play".
    """
    views = []
    for path in sorted(LAYOUTS.rglob("*.yml"), key=lambda p: p.stem):
        if views and views[-1][1] == path.stem:
            raise LayoutError(f"{path.stem}.yml stands in two folders of "
                              f"{LAYOUTS.relative_to(ROOT).as_posix()}")
        views.append((path, path.stem, "/views/" + path.relative_to(LAYOUTS).as_posix(), HOST))
    templates = [(path, f"templates/{path.stem}", f"/templates/{path.name}", TEMPLATE)
                 for path in sorted(TEMPLATES.glob("*.yml"))]
    for path in sorted(GAMES.glob("*/templates/*.yml")):
        game = path.parent.parent.name
        templates.append((path, f"{game}/templates/{path.stem}",
                          f"/games/{game}/templates/{path.name}", TEMPLATE))
    slides = []
    for path in sorted(GAMES.glob("*/slides/*.yml")):
        game = path.parent.parent.name
        slides.append((path, f"{game}/{path.stem}", f"/games/{game}/slides/{path.name}", SLIDE))
    return templates + views + slides


def raw(path):
    """Gets a file's text as a raw string literal and its size in bytes."""
    text = path.read_text(encoding="utf-8").replace("\r\n", "\n")
    if f"){DELIMITER}\"" in text:
        raise LayoutError(f"{path.name} holds ){DELIMITER}\", which ends the raw string")
    return f'R"{DELIMITER}({text}){DELIMITER}"', len(text.encode("utf-8"))


def write(path, stamp, contents):
    """Writes a header where the content below its stamp changed. Gets whether it wrote."""
    # The header opens with what wrote it, from what and when. The time stays where the files stay
    # the same.
    if path.exists() and path.read_text(encoding="utf-8").split("\n", 2)[-1] == contents:
        return False
    path.write_text(stamp + contents, encoding="utf-8", newline="\n")
    return True


def generate_shows():
    """Writes the header of the host's light shows where its content changed. Gets whether it wrote."""
    lines = [
        "#pragma once",
        "#include <stddef.h>",
        "",
        "/// A light show of the host, which the firmware carries unchanged.",
        "struct HostShowFile {",
        "    const char* name;   // the file's name without .lights, such as \"boot\"",
        "    const char* text;",
        "    size_t bytes;",
        "};",
        "",
        "static constexpr HostShowFile HOST_SHOW_FILES[] = {",
    ]
    found = sorted(SHOWS.glob("*.lights"))
    if not found:
        raise LayoutError(f"{SHOWS.relative_to(ROOT).as_posix()} holds no light show")
    for path in found:
        literal, size = raw(path)
        lines.append(f'    {{"{path.stem}", {literal}, {size}}},')
    lines.extend([
        "};",
        "",
        "static constexpr size_t HOST_SHOW_COUNT = sizeof HOST_SHOW_FILES / sizeof HOST_SHOW_FILES[0];",
        "",
    ])
    stamp = ("// Generated by firmware/tools/view-layouts.py from firmware/src/resources/lights/*.lights on\n"
             f"// {datetime.now():%Y-%m-%d %H:%M}. Edits are lost at the next run.\n")
    return write(SHOWS_GENERATED, stamp, "\n".join(lines))


def generate():
    """Writes the header where its content changed. Gets whether it wrote."""
    lines = [
        "#pragma once",
        "#include \"components/slide-files.h\"",
        "#include <stddef.h>",
        "",
        "static constexpr SlideFile VIEW_LAYOUT_FILES[] = {",
    ]
    found = files()
    for path, name, card, format in found:
        literal, size = raw(path)
        lines.append(f'    {{"{name}", "{card}", {literal}, {size}, {format}}},')
    lines.extend([
        "};",
        "",
        "static constexpr size_t VIEW_LAYOUT_COUNT = sizeof VIEW_LAYOUT_FILES / sizeof VIEW_LAYOUT_FILES[0];",
        "",
    ])
    if not any(format == HOST for _, _, _, format in found):
        raise LayoutError(f"{LAYOUTS.relative_to(ROOT).as_posix()} holds no layout file")
    stamp = ("// Generated by firmware/tools/view-layouts.py from firmware/src/resources/{templates,views}/\n"
             f"// and firmware/src/resources/games/ on {datetime.now():%Y-%m-%d %H:%M}. "
             "Edits are lost at the next run.\n")
    return write(GENERATED, stamp, "\n".join(lines))


if __name__ == "__main__":
    try:
        wrote = generate()
        wrote_shows = generate_shows()
    except (OSError, LayoutError) as e:
        print("view-layouts.py: " + str(e), file=sys.stderr)
        sys.exit(1)
    for path, did in ((GENERATED, wrote), (SHOWS_GENERATED, wrote_shows)):
        rel = path.relative_to(ROOT).as_posix()
        print("view layouts: " + ("wrote " + rel if did else rel + " is current"))
