"""Checks the machine config schema and YAML files, or generates the firmware config header."""

import argparse
import json
import re
import sys
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCHEMA = ROOT / "firmware" / "src" / "components" / "config.schema.json"
CONFIG = ROOT / "firmware" / "src" / "resources" / "config.yml"
GENERATED = ROOT / "firmware" / "src" / "components" / "config-keys.h"

# The name of a rule's key that stands for any name of a section, and the one for any entry of a list
ANY_NAME = "*"
ANY_ENTRY = "#"
KINDS = {"integer": "INTEGER", "number": "NUMBER", "boolean": "SWITCH", "string": "TEXT"}


class SchemaError(Exception):
    pass


def load_schema():
    try:
        return json.loads(SCHEMA.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as e:
        raise SchemaError(f"{SCHEMA}: {e}") from e


def schema_rules(schema):
    """Returns the value rules and the literal keys, refusing schema features the firmware cannot check.

    A rule is (key, kind, minimum, maximum, choices, description). A section whose names are free,
    given by additionalProperties as a schema, adds ANY_NAME to the keys below it, and a list adds
    ANY_ENTRY. A key that passes neither is literal and gets a constant in config-keys.h.
    """
    rules = []
    literal = []

    def types_of(node, key):
        kind = node.get("type")
        kinds = kind if isinstance(kind, list) else [kind]
        if not kinds or any(k not in ("object", "array", "null", *KINDS) for k in kinds):
            raise SchemaError(f"{key or '<root>'}: unsupported value type {kind!r}")
        if len(set(kinds)) != len(kinds):
            raise SchemaError(f"{key or '<root>'}: a value type stands twice")
        return kinds

    def walk_section(node, key, free):
        allowed = {"$schema", "title", "type", "additionalProperties", "properties", "description"}
        unknown = set(node) - allowed
        if unknown:
            raise SchemaError(f"{key or '<root>'}: unsupported schema construct {sorted(unknown)[0]}")
        if node.get("type") != "object":
            raise SchemaError(f"{key or '<root>'}: a section holds nothing else")
        names = node.get("additionalProperties")
        properties = node.get("properties", {})
        if names is False:
            if not isinstance(properties, dict) or not properties:
                raise SchemaError(f"{key or '<root>'}: object properties must be an object")
        elif isinstance(names, dict):
            if properties:
                raise SchemaError(f"{key}: a section of free names holds no fixed names")
        else:
            raise SchemaError(f"{key or '<root>'}: additionalProperties must be false or a schema")
        if key and not free:
            literal.append(key)
        for name, child in properties.items():
            if not isinstance(name, str) or not name or "." in name or name in (ANY_NAME, ANY_ENTRY):
                raise SchemaError(f"{key or '<root>'}: property names must be nonempty and contain no dots")
            walk(child, f"{key}.{name}" if key else name, free)
        if isinstance(names, dict):
            walk(names, f"{key}.{ANY_NAME}", True)

    def walk(node, key, free):
        if not isinstance(node, dict):
            raise SchemaError(f"{key or '<root>'}: schema entries must be objects")
        kinds = types_of(node, key)
        if "object" in kinds:
            walk_section(node, key, free)
            return

        allowed = {"type", "default", "minimum", "maximum", "description", "enum", "items"}
        unknown = set(node) - allowed
        if unknown:
            raise SchemaError(f"{key}: unsupported schema construct {sorted(unknown)[0]}")
        values = [k for k in kinds if k not in ("null", "array")]
        if len(values) > 1:
            raise SchemaError(f"{key}: unsupported value type {node.get('type')!r}")
        if "array" in kinds:
            if not isinstance(node.get("items"), dict):
                raise SchemaError(f"{key}: a list needs items")
        elif "items" in node:
            raise SchemaError(f"{key}: items belong to a list")
        if not values:
            for construct in ("default", "minimum", "maximum", "enum"):
                if construct in node:
                    raise SchemaError(f"{key}: {construct} belongs to a value")
            if not free:
                literal.append(key)
            walk(node["items"], f"{key}.{ANY_ENTRY}", True)
            return
        kind = values[0]
        # A free name and a list's entry have no default, since no part reads them by a fixed key.
        if "default" in node:
            default = node["default"]
        elif free:
            default = None
        else:
            raise SchemaError(f"{key}: every key needs a default")
        if default is None and not free and "null" not in kinds:
            raise SchemaError(f"{key}: a default of null needs the type null")
        choices = None
        minimum = maximum = 0
        if kind == "boolean":
            if (default is not None and type(default) is not bool) or "minimum" in node or "maximum" in node:
                raise SchemaError(f"{key}: a boolean needs a boolean default and no range")
        elif kind == "string":
            if "minimum" in node or "maximum" in node:
                raise SchemaError(f"{key}: a text has no range")
            if "enum" in node:
                choices = [c for c in node["enum"] if c is not None]
                if not choices or any(not isinstance(c, str) or not c or "|" in c for c in choices):
                    raise SchemaError(f"{key}: a choice is a nonempty text without |")
                if ("null" in kinds) != (None in node["enum"]):
                    raise SchemaError(f"{key}: the type null and the choice null go together")
            if default is not None and (not isinstance(default, str) or (choices and default not in choices)):
                raise SchemaError(f"{key}: a text needs a text default among its choices")
        else:
            if "enum" in node:
                raise SchemaError(f"{key}: only a text takes choices")
            if default is not None and (isinstance(default, bool) or not isinstance(default, (int, float))):
                raise SchemaError(f"{key}: a number needs a numeric default")
            minimum = node.get("minimum")
            maximum = node.get("maximum")
            if (isinstance(minimum, bool) or not isinstance(minimum, (int, float))
                    or isinstance(maximum, bool) or not isinstance(maximum, (int, float))):
                raise SchemaError(f"{key}: numeric keys need minimum and maximum")
            if minimum > maximum or (default is not None and (default < minimum or default > maximum)):
                raise SchemaError(f"{key}: default and range do not agree")
            bounds = (minimum, maximum) if default is None else (default, minimum, maximum)
            if kind == "integer" and any(int(value) != value for value in bounds):
                raise SchemaError(f"{key}: integer defaults and bounds must be whole numbers")
        if not free:
            literal.append(key)
        rules.append((key, "CHOICE" if choices else KINDS[kind], minimum, maximum,
                      "|".join(choices) if choices else None, node.get("description", "")))
        if "array" in kinds:
            walk(node["items"], f"{key}.{ANY_ENTRY}", True)

    walk_section(schema, "", False)
    names = {}
    for key in literal:
        name = key.replace(".", "_").upper()
        if not re.fullmatch(r"[A-Z_][A-Z0-9_]*", name):
            raise SchemaError(f"{key}: cannot make a C++ identifier from the key")
        if name in names:
            raise SchemaError(f"{key}: C++ key name {name} collides with {names[name]}")
        names[name] = key
    return rules, literal


def generate():
    schema = load_schema()
    rules, literal = schema_rules(schema)
    descriptions = {key: description for key, _, _, _, _, description in rules}
    lines = [
        "#pragma once",
        "#include <stdint.h>",
        "namespace ConfigKey {",
    ]
    for key in literal:
        name = key.replace(".", "_").upper()
        if descriptions.get(key):
            lines.append(f"// {descriptions[key]}")
        lines.append(f'constexpr const char* {name} = "{key}";')
    lines.extend([
        "}   // namespace ConfigKey",
        "",
        "/// What a rule's value holds: a number, a whole number, a switch, any text, or one of the",
        "/// texts the rule's choices name",
        "enum class ConfigRuleKind : uint8_t { INTEGER, NUMBER, SWITCH, TEXT, CHOICE };",
        "/// A key the file may hold and what its value may be. A name * of the key stands for any",
        "/// name of a section, and a name # for any entry of a list.",
        "struct ConfigRule {",
        "    const char* key;",
        "    ConfigRuleKind kind;",
        "    double minimum;",
        "    double maximum;",
        "    const char* choices = nullptr;   // CHOICE: the texts it takes, joined by |",
        "};",
        "static constexpr ConfigRule CONFIG_SCHEMA_RULES[] = {",
    ])
    for key, kind, minimum, maximum, choices, _ in rules:
        tail = f', "{choices}"' if choices else ""
        lines.append(f'    {{"{key}", ConfigRuleKind::{kind}, {float(minimum)!r}, {float(maximum)!r}{tail}}},')
    lines.extend(["};", ""])
    contents = "\n".join(lines)
    # The header opens with what wrote it, from what and when. The time stays where the keys stay
    # the same, so the build compiles nothing again.
    if GENERATED.exists() and GENERATED.read_text(encoding="utf-8").split("\n", 2)[-1] == contents:
        return
    stamp = ("// Generated by firmware/tools/config-schema.py from firmware/src/components/config.schema.json\n"
             f"// on {datetime.now():%Y-%m-%d %H:%M}. Edits are lost at the next run.\n")
    GENERATED.write_text(stamp + contents, encoding="utf-8", newline="\n")


def validation_errors(document, schema):
    from jsonschema import Draft202012Validator

    errors = []
    for error in sorted(Draft202012Validator(schema).iter_errors(document),
                        key=lambda e: (list(map(str, e.absolute_path)), e.message)):
        key = ".".join(str(part) for part in error.absolute_path) or "<root>"
        errors.append(f"{key}: {error.message}")
    return errors


def validate_file(path, schema):
    import yaml

    try:
        document = yaml.safe_load(path.read_text(encoding="utf-8"))
    except (OSError, yaml.YAMLError) as e:
        return [f"{path}: {e}"]
    return [f"{path}: {problem}" for problem in validation_errors(document, schema)]


def refuses(schema):
    """Gets whether schema_rules() refuses a schema."""
    try:
        schema_rules(schema)
    except SchemaError:
        return True
    return False


def self_test(schema, rules, literal):
    from jsonschema import Draft202012Validator

    Draft202012Validator.check_schema(schema)
    names = [key.replace(".", "_").upper() for key in literal]
    if len(names) != len(set(names)):
        raise SchemaError("self-test: colliding C++ key names were accepted")
    valid = {"lighting": {"adapter_a": 3}}
    if validation_errors(valid, schema):
        raise SchemaError("self-test: a valid config was rejected")
    unset = {"audio": {"music_volume": None}, "host": {"boot_film": None}}
    if validation_errors(unset, schema):
        raise SchemaError("self-test: an unset value was rejected")
    if not validation_errors({"unknown": True}, schema):
        raise SchemaError("self-test: an unknown key was accepted")
    if not validation_errors({"lighting": {"adapter_a": 99}}, schema):
        raise SchemaError("self-test: an out-of-range value was accepted")
    integer = {"type": "integer", "default": 0, "minimum": 0, "maximum": 1}
    if not refuses({
        "type": "object",
        "additionalProperties": False,
        "properties": {
            "a": {"type": "object", "additionalProperties": False, "properties": {"b_c": integer}},
            "a_b": {"type": "object", "additionalProperties": False, "properties": {"c": integer}},
        },
    }):
        raise SchemaError("self-test: colliding C++ key names were accepted")
    free = {
        "type": "object",
        "additionalProperties": False,
        "properties": {
            "a": {"type": "object", "additionalProperties": {
                "type": ["integer", "array"], "minimum": 0, "maximum": 9,
                "items": {"type": "integer", "minimum": 0, "maximum": 9},
            }},
            "b": {"type": ["string", "null"], "enum": ["X", "Y", None], "default": None},
        },
    }
    free_rules, free_literal = schema_rules(free)
    if [rule[:5] for rule in free_rules] != [
        ("a.*", "INTEGER", 0, 9, None), ("a.*.#", "INTEGER", 0, 9, None), ("b", "CHOICE", 0, 0, "X|Y"),
    ] or free_literal != ["a", "b"]:
        raise SchemaError("self-test: free names, lists or choices gave the wrong rules")
    for broken in (
        {"type": "array"},
        {"type": "string", "default": "Z", "enum": ["X"]},
        {"type": "string", "default": "X", "enum": ["X", None]},
        {"type": "integer", "minimum": 0, "maximum": 1},
        {"type": "integer", "default": None, "minimum": 0, "maximum": 1},
        {"type": ["integer", "string"], "default": 0, "minimum": 0, "maximum": 1},
    ):
        if not refuses({"type": "object", "additionalProperties": False, "properties": {"a": broken}}):
            raise SchemaError(f"self-test: the broken rule {broken} was accepted")
    print("config-schema.py: self-test passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--self-test", action="store_true", help="checks that invalid schemas and configs are caught")
    parser.add_argument("files", nargs="*", help="additional YAML config files to check")
    args = parser.parse_args()

    try:
        schema = load_schema()
        rules, literal = schema_rules(schema)
        from jsonschema import Draft202012Validator

        Draft202012Validator.check_schema(schema)
        if args.self_test:
            self_test(schema, rules, literal)
            return 0
        problems = []
        files = [CONFIG] + [Path(path) if Path(path).is_absolute() else ROOT / path for path in args.files]
        for path in files:
            problems.extend(validate_file(path, schema))
        if problems:
            print("\n".join(problems), file=sys.stderr)
            return 1
        for path in files:
            print(f"config-schema.py: valid: {path}")
        return 0
    except (ImportError, OSError, SchemaError) as e:
        print(f"config-schema.py: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
