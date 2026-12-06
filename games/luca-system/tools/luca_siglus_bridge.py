#!/usr/bin/env python3
"""Bridge Siglus .ss.txt pairs into LucaPak text-export manifests.

Only unique exact matches are applied automatically. Fuzzy, duplicated,
merged, split and Luca-only text stays unchanged and is reported for review.
"""
import argparse
import csv
from collections import Counter, defaultdict
from difflib import SequenceMatcher
from pathlib import Path
import re
import tempfile
import unicodedata

PAIR = re.compile(r"^([○●])([0-9]{10})\1(.*)$")
EXPORT_COLUMNS = ["id", "offset", "field", "opcode", "scenario_hex", "source_hex", "target_hex"]
LEGACY_EXPORT_COLUMNS = [col for col in EXPORT_COLUMNS if col != "field"]
EDIT_COLUMNS = ["id", "offset", "field", "source_hex", "current_hex", "target_hex"]
REPORT_COLUMNS = ["scenario", "id", "offset", "field", "opcode", "status", "score",
                  "source", "current", "siglus_id", "candidate_source", "candidate_target"]


def normalize(text):
    # Keep punctuation, case and inline commands significant; normalize
    # typography/whitespace only so distinct dialogue is not conflated.
    text = unicodedata.normalize("NFC", text).replace("\ufeff", "")
    text = text.replace("\\n", " ").replace("\r", " ").replace("\n", " ")
    return " ".join(text.split())


def read_siglus(path):
    pairs = {}
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        match = PAIR.fullmatch(line)
        if not match:
            continue
        mark, key, value = match.groups()
        row = pairs.setdefault(key, {})
        if mark in row:
            raise ValueError(f"Duplicate Siglus marker {key} in {path.name}")
        row[mark] = value
    return [(key, row["○"], row["●"]) for key, row in pairs.items()
            if normalize(row.get("○", "")) and normalize(row.get("●", ""))]


def decode_hex(text):
    return bytes.fromhex(text).decode("utf-8", errors="strict")


def read_luca(path):
    grouped = defaultdict(list)
    seen = set()
    with path.open(encoding="utf-8", newline="") as file:
        reader = csv.DictReader(file, delimiter="\t")
        if reader.fieldnames not in (EXPORT_COLUMNS, LEGACY_EXPORT_COLUMNS):
            raise ValueError("Expected LucaPak text-export TSV header")
        for row in reader:
            if None in row or any(value is None for value in row.values()):
                raise ValueError("Malformed Luca export row")
            row.setdefault("field", "0")
            key = (int(row["id"]), int(row["offset"]), int(row["field"]))
            if key in seen or min(key) < 0 or max(key) > 0xffffffff:
                raise ValueError("Duplicate or invalid Luca dialogue address")
            seen.add(key)
            row["scenario"] = decode_hex(row["scenario_hex"])
            row["source"] = decode_hex(row["source_hex"])
            row["current"] = decode_hex(row["target_hex"])
            grouped[row["scenario"]].append(row)
    return grouped


def match_rows(rows, pairs, threshold):
    by_text = defaultdict(list)
    for key, src, dst in pairs:
        by_text[normalize(src)].append((key, src, dst))
    counts = Counter(normalize(row["source"]) for row in rows)
    edits, reports = [], []
    used = set()
    for row in rows:
        source = normalize(row["source"])
        exact = by_text.get(source, [])
        candidate, score = None, 0.0
        if source and counts[source] == 1 and len(exact) == 1:
            candidate = exact[0]
            score = 1.0
            used.add(candidate[0])
            if candidate[2] == row["current"]:
                status = "unchanged"
            else:
                status = "imported"
                edits.append([row["id"], row["offset"], row["field"],
                              row["source_hex"], row["target_hex"],
                              candidate[2].encode("utf-8").hex()])
        elif exact:
            status = "ambiguous"
            candidate, score = exact[0], 1.0
        elif not source:
            status = "empty"
        else:
            status = "luca-only"
            # Bounded candidate search: report approximate candidates only;
            # large files avoid quadratic character-level comparisons.
            nearby = sorted(pairs, key=lambda p: abs(len(normalize(p[1])) -
                                                     len(source)))[:128]
            for pair in nearby:
                similarity = SequenceMatcher(None, source, normalize(pair[1]),
                                             autojunk=False).ratio()
                if similarity > score:
                    candidate, score = pair, similarity
            if candidate and score >= threshold:
                status = "review-fuzzy"
            else:
                candidate, score = None, 0.0
        reports.append([row["scenario"], row["id"], row["offset"], row["field"], row["opcode"],
                        status, f"{score:.3f}", row["source"], row["current"],
                        *(candidate or ("", "", ""))])
    scenario = rows[0]["scenario"] if rows else ""
    for key, src, dst in pairs:
        if key not in used:
            reports.append([scenario, "", "", "", "", "siglus-unmatched", "0.000",
                            "", "", key, src, dst])
    return edits, reports


def bridge(luca, siglus_dir, destination, threshold=0.72):
    if destination.exists() or destination.is_symlink():
        raise ValueError("Output directory must not exist")
    if not siglus_dir.is_dir():
        raise ValueError("Siglus input must be a directory")
    if not 0 <= threshold <= 1:
        raise ValueError("Review threshold must be between 0 and 1")
    files = defaultdict(list)
    for path in siglus_dir.glob("*.ss.txt"):
        if path.is_file():
            files[path.name[:-7].casefold()].append(path)
    all_edits, all_reports = [], []
    for scenario, rows in read_luca(luca).items():
        # Only use the filename portion; never follow paths embedded in PAKs.
        stem = scenario.replace("\\", "/").rsplit("/", 1)[-1]
        if stem.lower().endswith(".ss"):
            stem = stem[:-3]
        matches = files.get(stem.casefold(), [])
        pairs = read_siglus(matches[0]) if len(matches) == 1 else []
        edits, reports = match_rows(rows, pairs, threshold)
        if len(matches) != 1:
            for report in reports:
                report[5] = "ambiguous-file" if matches else "missing-file"
        all_edits.extend(edits)
        all_reports.extend(reports)
    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        stage = Path(tmp) / "bridge"
        stage.mkdir()
        for name, columns, rows in (
            ("edits.tsv", EDIT_COLUMNS, all_edits),
            ("review.tsv", REPORT_COLUMNS, all_reports),
            ("hd_candidates.tsv", REPORT_COLUMNS,
             [r for r in all_reports if r[5] == "luca-only"]),
        ):
            with (stage / name).open("w", encoding="utf-8", newline="") as file:
                writer = csv.writer(file, delimiter="\t", lineterminator="\n")
                writer.writerow(columns)
                writer.writerows(rows)
        if destination.exists() or destination.is_symlink():
            raise ValueError("Output directory appeared during conversion")
        stage.rename(destination)
    return len(all_edits), len(all_reports)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("luca_export", type=Path)
    parser.add_argument("siglus_dir", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--review-threshold", type=float, default=0.72)
    args = parser.parse_args()
    try:
        edits, reports = bridge(args.luca_export, args.siglus_dir, args.output,
                                args.review_threshold)
        print(f"Prepared {edits} edits and {reports} report rows")
    except (OSError, ValueError, csv.Error) as error:
        parser.exit(1, f"luca_siglus_bridge: {error}\n")


if __name__ == "__main__":
    main()
