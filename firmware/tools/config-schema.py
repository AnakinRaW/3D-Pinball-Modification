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


class SchemaError(Exception):
    pass


def load_schema():
    try:
        return json.loads(SCHEMA.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as e:
        raise SchemaError(f"{SCHEMA}: {e}") from e


def schema_rules(schema):
    """Returns supported leaf rules, refusing schema features the firmware cannot check."""
    rules = []

    def walk(node, key):
        if not isinstance(node, dict):
            raise SchemaError(f"{key or '<root>'}: schema entries must be objects")
        if node.get("type") == "object":
            allowed = {"$schema", "title", "type", "additionalProperties", "properties"}
            unknown = set(node) - allowed
            if unknown:
                raise SchemaError(f"{key or '<root>'}: unsupported schema construct {sorted(unknown)[0]}")
            if node.get("additionalProperties") is not False:
                raise SchemaError(f"{key or '<root>'}: additionalProperties must be false")
            properties = node.get("properties")
            if not isinstance(properties, dict):
                raise SchemaError(f"{key or '<root>'}: object properties must be an object")
            for name, child in properties.items():
                if not isinstance(name, str) or not name or "." in name:
                    raise SchemaError(f"{key or '<root>'}: property names must be nonempty and contain no dots")
                walk(child, f"{key}.{name}" if key else name)
            return

        allowed = {"type", "default", "minimum", "maximum", "description"}
        unknown = set(node) - allowed
        if unknown:
            raise SchemaError(f"{key}: unsupported schema construct {sorted(unknown)[0]}")
        kind = node.get("type")
        if isinstance(kind, list):
            value_types = [value for value in kind if value != "null"]
            if kind.count("null") != 1 or len(value_types) != 1:
                raise SchemaError(f"{key}: unsupported value type {kind!r}")
            kind = value_types[0]
        if kind not in ("integer", "number", "boolean"):
            raise SchemaError(f"{key}: unsupported value type {kind!r}")
        if "default" not in node:
            raise SchemaError(f"{key}: every key needs a default")
        default = node["default"]
        if kind == "boolean":
            if type(default) is not bool or "minimum" in node or "maximum" in node:
                raise SchemaError(f"{key}: a boolean needs a boolean default and no range")
            minimum = maximum = 0
        else:
            if isinstance(default, bool) or not isinstance(default, (int, float)):
                raise SchemaError(f"{key}: a number needs a numeric default")
            minimum = node.get("minimum")
            maximum = node.get("maximum")
            if (isinstance(minimum, bool) or not isinstance(minimum, (int, float))
                    or isinstance(maximum, bool) or not isinstance(maximum, (int, float))):
                raise SchemaError(f"{key}: numeric keys need minimum and maximum")
            if minimum > maximum or default < minimum or default > maximum:
                raise SchemaError(f"{key}: default and range do not agree")
            if kind == "integer" and any(int(value) != value for value in (default, minimum, maximum)):
                raise SchemaError(f"{key}: integer defaults and bounds must be whole numbers")
        rules.append((key, kind, minimum, maximum, node.get("description", "")))

    walk(schema, "")
    names = {}
    for key, _, _, _, _ in rules:
        name = key.replace(".", "_").upper()
        if not re.fullmatch(r"[A-Z_][A-Z0-9_]*", name):
            raise SchemaError(f"{key}: cannot make a C++ identifier from the key")
        if name in names:
            raise SchemaError(f"{key}: C++ key name {name} collides with {names[name]}")
        names[name] = key
    return rules


def generate():
    schema = load_schema()
    rules = schema_rules(schema)
    kinds = {"integer": "INTEGER", "number": "NUMBER", "boolean": "SWITCH"}
    lines = [
        "#pragma once",
        "#include <stdint.h>",
        "namespace ConfigKey {",
    ]
    for key, _, _, _, description in rules:
        name = key.replace(".", "_").upper()
        if description:
            lines.append(f"// {description}")
        lines.append(f'constexpr const char* {name} = "{key}";')
    lines.extend([
        "}   // namespace ConfigKey",
        "",
        "enum class ConfigRuleKind : uint8_t { INTEGER, NUMBER, SWITCH };",
        "struct ConfigRule {",
        "    const char* key;",
        "    ConfigRuleKind kind;",
        "    double minimum;",
        "    double maximum;",
        "};",
        "static constexpr ConfigRule CONFIG_SCHEMA_RULES[] = {",
    ])
    for key, kind, minimum, maximum, _ in rules:
        lines.append(f'    {{"{key}", ConfigRuleKind::{kinds[kind]}, {float(minimum)!r}, {float(maximum)!r}}},')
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


def self_test(schema, rules):
    from jsonschema import Draft202012Validator

    Draft202012Validator.check_schema(schema)
    names = [key.replace(".", "_").upper() for key, _, _, _, _ in rules]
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
    try:
        schema_rules({
            "type": "object",
            "additionalProperties": False,
            "properties": {
                "a": {"type": "object", "additionalProperties": False, "properties": {
                    "b_c": {"type": "integer", "default": 0, "minimum": 0, "maximum": 1}
                }},
                "a_b": {"type": "object", "additionalProperties": False, "properties": {
                    "c": {"type": "integer", "default": 0, "minimum": 0, "maximum": 1}
                }},
            },
        })
    except SchemaError:
        pass
    else:
        raise SchemaError("self-test: colliding C++ key names were accepted")
    print("config-schema.py: self-test passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--self-test", action="store_true", help="checks that invalid schemas and configs are caught")
    parser.add_argument("files", nargs="*", help="additional YAML config files to check")
    args = parser.parse_args()

    try:
        schema = load_schema()
        rules = schema_rules(schema)
        from jsonschema import Draft202012Validator

        Draft202012Validator.check_schema(schema)
        if args.self_test:
            self_test(schema, rules)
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