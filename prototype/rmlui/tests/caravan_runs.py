"""Run isolated caravan scenarios sequentially with the food-year test on PATH's runtime dependencies."""
import argparse
import csv
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[3]
SETTINGS = ROOT / "content/JSON/newgame.json"
RESULTS = ROOT / "build/caravan-results"
FIELDS = "tick living bread fruit wine grain seeds".split()
SAMPLE = re.compile(r"Default supplies " + " ".join(key + r" (\d+)" for key in FIELDS))
LOSS = re.compile(r"Default caravan loss tick (\d+) year (\d+) gnome (\d+) last hunger ([-.\d]+) thirst ([-.\d]+)")


def save(path, data):
    temp = path.with_suffix(".tmp")
    temp.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    temp.replace(path)


def run(args, scenario):
    now = datetime.now(timezone.utc)
    folder = RESULTS / (now.strftime("%Y%m%dT%H%M%S%fZ") + "-" + scenario)
    folder.mkdir(parents=True)
    kits = scenario == "kits"
    recipes = scenario == "recipes"
    database = args.exe.parent / "content/db/ingnomia.db.sql"
    env = os.environ.copy()
    env.update(KNOMIRA_RUN_FOOD_YEAR="1", KNOMIRA_DEFAULT_CARAVAN="1",
               KNOMIRA_DEFAULT_NEWGAME_FILE=str(SETTINGS), KNOMIRA_FOOD_YEARS=str(args.years),
               KNOMIRA_TEST_RECIPES=str(int(recipes)), KNOMIRA_WORKSHOP_KITS=str(int(kits)),
               KNOMIRA_DEFAULT_FORAGE=str(int(scenario == "forage-farms")),
               KNOMIRA_DEFAULT_FARM_SETUP=str(int(scenario in ("farms", "forage-farms"))),
               KNOMIRA_PLAYABLE_WORLD=str(int(not args.bundled_world)))
    info = dict(scenario=scenario, started=now.isoformat(), years=None if kits or recipes else args.years, seed=120531,
                world="bundled" if args.bundled_world else "playable", ticks_per_minute=None if kits or recipes else 1,
                recipes=[], expression_errors=0,
                database_sha256=hashlib.sha256(database.read_bytes()).hexdigest(),
                executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                caravan_sha256=hashlib.sha256(SETTINGS.read_bytes()).hexdigest(),
                status="incomplete", losses=[])
    path = folder / "result.json"
    save(path, info)
    print(folder, flush=True)
    start = time.monotonic()
    with (folder / "run.log").open("wb") as log:
        result = subprocess.run([str(args.exe)], cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
    info.update(seconds=round(time.monotonic() - start, 2), exit_code=result.returncode)
    rows = []
    used_inputs = {}
    for line in (folder / "run.log").read_text(errors="replace").splitlines():
        if match := re.fullmatch(r"Dorm beds (\d+)", line):
            info["beds"] = int(match[1])
        if match := re.fullmatch(r"Strawberries planted (\d+)", line):
            info["planted"] = int(match[1])
        if line == "Granite wall complete":
            info["granite_wall"] = True
        if line.startswith("Error: ERR000"):
            info["expression_errors"] += 1
        if match := re.fullmatch(r"Workshop kits assembled tick (\d+)", line):
            info["assembly_tick"] = int(match[1])
        if match := re.fullmatch(r"Workshop (\w+) recipe (\w+) tick (\d+) free (\d+) -> (\d+)", line):
            info["recipes"].append(dict(shop=match[1], recipe=match[2], tick=int(match[3]),
                                        before=int(match[4]), after=int(match[5])))
        if match := re.fullmatch(r"Recipe (\w+) (\w+) (\w+) (\S+) expected (\d+) made (\d+) stored (\d+) used (\d+) tick (\d+)", line):
            info["recipes"].append(dict(shop=match[1], recipe=match[2], output=match[3], material=match[4],
                                        expected=int(match[5]), made=int(match[6]), stored=int(match[7]),
                                        used=int(match[8]), tick=int(match[9])))
        if match := re.fullmatch(r"Ingredient (\w+) used (\d+)", line):
            used_inputs[match[1]] = int(match[2])
        if match := re.fullmatch(r"Recipe totals (\d+) of (\d+)", line):
            info.update(passed_recipes=int(match[1]), total_recipes=int(match[2]))
        if match := SAMPLE.fullmatch(line):
            rows.append(dict(zip(FIELDS, map(int, match.groups()))))
        if match := LOSS.fullmatch(line):
            info["losses"].append(dict(zip(("tick", "year", "id", "hunger", "thirst"), match.groups())))
        if line.startswith("Food year failed"):
            info["error"] = line
    with (folder / "daily.csv").open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=FIELDS)
        writer.writeheader()
        writer.writerows(rows)
    if rows:
        info.update(initial=rows[0], final=rows[-1])
    if recipes:
        for row in info["recipes"]:
            row["used"] = used_inputs.get(row["output"], row["used"])
            row["passed"] = row["made"] == row["expected"] == row["stored"] and bool(row["used"])
        with (folder / "recipes.csv").open("w", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames="shop recipe output material expected made stored used tick passed".split())
            writer.writeheader()
            writer.writerows(info["recipes"])
        complete = (result.returncode == 0 and info.get("total_recipes", 0) >= 33 and
                    info["total_recipes"] == info["passed_recipes"] == len(info["recipes"]) and
                    all(row["passed"] for row in info["recipes"]))
        info["status"] = "verified" if complete else "error"
    elif kits:
        complete = (result.returncode == 0 and "assembly_tick" in info and
                    info.get("beds") == 10 and info.get("planted") == 8 and info.get("granite_wall") and
                    [r["recipe"] for r in info["recipes"]] == ["FlourKitchen", "Bread", "Beer", "Plank"])
        info["status"] = "assembled" if complete else "error"
    elif result.returncode == 1 and info["losses"]:
        info["status"] = "loss"
    elif result.returncode == 0 and len(rows) > 1 and not info["losses"]:
        info["status"] = "passed"
    else:
        info["status"] = "error"
    save(path, info)
    print(info["status"], info.get("final", folder.name), info["seconds"], "seconds", flush=True)
    return info["status"]


def summarize():
    """Rebuild the comparison without running a simulation or changing past results."""
    columns = ["run", "scenario", "world", "status", "exit_code", "seconds", "years",
               "seed", "first_sample_without_bread_or_strawberries", *FIELDS,
               "last_hunger", "last_thirst", "assembly_tick", "beds", "planted", "granite_wall", "expression_errors", "passed_recipes", "total_recipes", "database_sha256", "executable_sha256", "caravan_sha256"]
    RESULTS.mkdir(parents=True, exist_ok=True)
    with (RESULTS / "comparison.csv").open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=columns, extrasaction="ignore")
        writer.writeheader()
        for path in sorted(RESULTS.glob("*/result.json")):
            info = json.loads(path.read_text(encoding="utf-8"))
            loss = next(iter(info["losses"]), {})
            row = dict(info, run=path.parent.name, last_hunger=loss.get("hunger"),
                       last_thirst=loss.get("thirst"), **info.get("final", {}))
            daily = path.with_name("daily.csv")
            if daily.exists():
                with daily.open(newline="") as samples:
                    row["first_sample_without_bread_or_strawberries"] = next(
                        (r["tick"] for r in csv.DictReader(samples) if r["bread"] == r["fruit"] == "0"), "")
            writer.writerow(row)
    print(RESULTS / "comparison.csv")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/lifecycle/Debug/knomira_food_year_test.exe")
    parser.add_argument("--years", type=int, choices=(1, 3, 5, 10), default=10)
    parser.add_argument("--bundled-world", action="store_true")
    parser.add_argument("--summary", action="store_true", help="Rebuild comparison.csv only")
    parser.add_argument("scenarios", nargs="*", metavar="idle|farms|forage-farms|kits|recipes")
    args = parser.parse_args()
    if args.summary:
        summarize()
        return 0
    if not args.scenarios or set(args.scenarios) - {"idle", "farms", "forage-farms", "kits", "recipes"}:
        parser.error("Choose one or more scenarios from idle, farms, forage-farms, kits, recipes")
    if {"kits", "recipes"}.intersection(args.scenarios) and args.bundled_world:
        parser.error("Workshop kits require the playable world")
    args.exe = args.exe.resolve(strict=True)
    if not os.environ.get("KNOMIRA_TEST_CONTENT_DIR"):
        parser.error("Set KNOMIRA_TEST_CONTENT_DIR to the authorized asset directory")
    failed = False
    for scenario in args.scenarios:
        status = run(args, scenario)
        summarize()
        if status == "error":
            return 2
        failed |= status == "loss"
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
