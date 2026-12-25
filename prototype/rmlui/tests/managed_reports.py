"""Build daily, resource and decision reports from live or completed managed logs."""
import csv
import json
import sys
from pathlib import Path


def export(folder, name, rows):
    if not rows:
        return
    path = folder / name
    with path.with_suffix(".tmp").open("w", newline="", encoding="utf8") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    path.with_suffix(".tmp").replace(path)


def summarize(path):
    folder = path.with_suffix("")
    folder.mkdir(exist_ok=True)
    days, stock, events = [], [], []
    summary = dict(status="incomplete", log=path.name, losses=[], errors=[])
    for line in path.read_text(encoding="utf8", errors="replace").splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "Managed":
            summary.update(seed=int(parts[2]), start_tick=int(parts[6]), ticks_per_minute=int(parts[-1]))
        elif parts[0] == "Day" and len(parts) == 21:
            days.append(dict(day=int(parts[1]), tick=int(parts[3]), year=int(parts[5]), season=parts[6],
                             **dict(zip(parts[7::2], map(int, parts[8::2])))))
        elif parts[0] == "Stock" and len(parts) == 13:
            stock.append(dict(day=days[-1]["day"], tick=int(parts[1]), pile=parts[2],
                              item=parts[3], material=parts[4], **dict(zip(parts[5::2], map(int, parts[6::2])))))
        elif parts[0] in ("Order", "Loss"):
            events.append(dict(tick=int(parts[1]), day=(int(parts[1])-summary["start_tick"])/14400,
                               kind=parts[0], decision=" ".join(parts[2:])))
            if parts[0] == "Loss":
                summary["losses"].append(line)
        elif parts[0] == "Finish":
            summary.update(dict(zip(parts[1::2], map(int, parts[2::2]))))
        elif parts[0] == "Exit":
            summary["exit"] = int(parts[1])
        elif "failed" in line or "Error:" in line:
            summary["errors"].append(line)
    if days:
        summary.update(latest=days[-1], min_hunger=min(d["hunger"] for d in days),
                       min_thirst=min(d["thirst"] for d in days))
    resources = {}
    for row in stock:
        resources.setdefault(row["day"], {})[row["item"] + "_" + row["material"]] = row["free"]
    years = []
    for start in range(0, len(days), 48):
        group = days[start:start+48]
        if len(group) < 48 or len(resources.get(group[-1]["day"], {})) < 10:
            continue
        if any(len(resources.get(d["day"], {})) != 10 for d in group):
            continue
        values = [resources[d["day"]] for d in group]
        wine = [v["Wine_Apple"] + v["Wine_Strawberry"] for v in values]
        fruit = [v["Fruit_Strawberry"] for v in values]
        years.append(dict(elapsed_year=start//48+1, originals=group[-1]["original"],
                          min_hunger=min(d["hunger"] for d in group), min_thirst=min(d["thirst"] for d in group),
                          min_fruit=min(fruit), min_wine=min(wine), last_fruit=fruit[-1], last_wine=wine[-1],
                          last_seeds=values[-1]["Seed_Strawberry"],
                          orders=sum(start <= event["day"] < start+48 for event in events if event["kind"]=="Order")))
    export(folder,"yearly.csv",years)
    if "exit" in summary:
        complete = (len(years)==10 and [d["day"] for d in days]==list(range(480))
                    and all(len(v)==10 for v in resources.values()) and len(stock)==4800 and len({s["pile"] for s in stock})==10
                    and len({(s["item"],s["material"]) for s in stock})==10
                    and summary.get("ticks")==6912000 and summary.get("years")==10)
        summary["status"] = ("passed" if complete and summary.get("originals")==10 and not summary["losses"]
                             and summary["exit"]==0 else "failed")
    export(folder,"daily.csv",days)
    export(folder,"stockpiles.csv",stock)
    export(folder,"decisions.csv",events)
    (folder/"summary.json").write_text(json.dumps(summary,indent=2)+"\n",encoding="utf8")
    print(path.name,summary["status"],summary.get("latest"),len(stock),"resource observations")


if __name__ == "__main__":
    for arg in sys.argv[1:]:
        summarize(Path(arg))
