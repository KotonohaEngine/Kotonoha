#!/usr/bin/env python3
"""Convert Yoremi menu catalogs or literal patch tables to native translations.

No executable is patched, no DLL is generated, and no Python input is executed.
"""
import argparse
import ast
from collections import defaultdict
import json
from pathlib import Path
import tempfile


ENCODINGS = {"utf-8", "utf-16le", "utf-16-le", "cp932", "shift_jis"}


def pairs(path, language):
    if path.stat().st_size > 16 * 1024 * 1024:
        raise ValueError("Menu catalog exceeds the input limit")
    raw = path.read_text(encoding="utf-8-sig")
    if path.suffix.lower() == ".py":
        parsed = ast.parse(raw)
        values = [node.value for node in parsed.body
                  if isinstance(node, ast.Assign)
                  and any(isinstance(t, ast.Name) and t.id == "PATCHES"
                          for t in node.targets)]
        if len(values) != 1:
            raise ValueError("Expected one literal PATCHES assignment")
        table = ast.literal_eval(values[0])
        if not isinstance(table, (list, tuple)):
            raise ValueError("PATCHES must be a literal sequence")
        for row in table:
            if (not isinstance(row, (tuple, list)) or len(row) < 3
                    or not isinstance(row[0], int)):
                raise ValueError("Invalid literal PATCHES row")
            source, target = row[1:3]
            encoding = next((v.lower() for v in row[3:] if isinstance(v, str)
                             and v.lower() in ENCODINGS), "utf-8")
            if isinstance(source, bytes):
                source = source.decode(encoding)
            if isinstance(target, bytes):
                target = target.decode(encoding)
            yield source, target
        return
    data = json.loads(raw)
    if not isinstance(data, dict):
        raise ValueError("Expected a menu JSON dictionary")
    if "entries" in data:
        if not isinstance(data["entries"], list):
            raise ValueError("Catalog entries must be an array")
        for row in data["entries"]:
            if not isinstance(row, dict):
                raise ValueError("Invalid menu catalog entry")
            if language in row and "en" in row:
                yield row["en"], row[language]
    else:
        for key, value in data.get("nodo", data).items():
            yield key, value


def convert(path, language):
    found = defaultdict(set)
    for source, target in pairs(path, language):
        if not isinstance(source, str) or not isinstance(target, str):
            raise ValueError("Menu labels must be strings")
        if not source or "\0" in source or "\0" in target:
            raise ValueError("Empty source or NUL in menu label")
        if target.strip() and source != target:
            found[source].add(target)
    result = {key: next(iter(vals)) for key, vals in found.items()
              if len(vals) == 1}
    conflicts = {key: sorted(vals) for key, vals in found.items()
                 if len(vals) > 1}
    return result, conflicts


def write_json(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n",
                    encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output_directory", type=Path)
    parser.add_argument("--language", default="fr")
    args = parser.parse_args()
    try:
        destination = args.output_directory
        if destination.exists() or destination.is_symlink():
            raise ValueError("Output directory must not exist")
        labels, conflicts = convert(args.source, args.language)
        with tempfile.TemporaryDirectory(dir=destination.parent) as temp:
            stage = Path(temp) / "menu"
            stage.mkdir()
            write_json(stage / "translation.json", {"nodo": labels})
            write_json(stage / "conflicts.json", conflicts)
            if destination.exists() or destination.is_symlink():
                raise ValueError("Output appeared during conversion")
            stage.rename(destination)
        print(f"Converted {len(labels)} labels; {len(conflicts)} conflicts")
    except (OSError, ValueError, SyntaxError, UnicodeError) as error:
        parser.exit(1, f"luca_menu_catalog: {error}\n")


if __name__ == "__main__":
    main()
