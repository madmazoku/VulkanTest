"""Summarize frame-budget probe logs into per-scenario and pooled CSV reports."""
import argparse
import csv
import math
from pathlib import Path
import re
from statistics import mean

CPU_FIELDS = ("active", "events", "input", "physics", "steps", "visibility",
              "render", "mesh_upload", "wait", "other", "interval")
GPU_FIELDS = ("turf", "sky_bake", "contact", "visibility", "uniform", "shadow",
              "ball_light", "scene", "floor", "frame_walls", "pits", "inner_walls",
              "ball", "sky", "overlays", "output", "composite", "hud", "total")
EVENT_GPU_FIELDS = ("turf", "sky_bake", "contact", "total")
RUN_NAME = re.compile(r"(.+)-(\d+)-(\d+fps)\.log")


def fields(line):
    return {name: float(value) for name, value
            in re.findall(r"(\w+)=(-?\d+(?:\.\d+)?)", line)}


def read_run(path, frame_count):
    """Read a complete run. The final GPU queries may remain in flight."""
    cpu, gpu = {}, {}
    event = None
    complete = False
    for line in path.read_text(encoding="utf-8-sig", errors="replace").splitlines():
        if "BUDGET_CPU frame=" in line:
            data = fields(line)
            cpu[int(data["frame"])] = data
        elif "BUDGET_GPU frame=" in line:
            data = fields(line)
            gpu[int(data["frame"])] = data
        elif "BUDGET_EVENT " in line:
            event = fields(line)
        elif "BUDGET_DONE frames=" in line:
            complete = fields(line)["frames"] == frame_count
    if not complete:
        raise ValueError(f"Incomplete run: {path}")
    if event is None:
        raise ValueError(f"Missing initialization event: {path}")
    return cpu, gpu, event


def percentile_95(values):
    ordered = sorted(values)
    return ordered[math.ceil(.95 * len(ordered)) - 1]


def summarize(cpu, gpu):
    """Average additive times over matched frames and retain tail latency."""
    result = {key: mean(row[key] for row in cpu) for key in CPU_FIELDS}
    result.update({"fps": 1000 / result["interval"],
                   "cpu_p95": percentile_95([row["active"] for row in cpu]),
                   "interval_p95": percentile_95([row["interval"] for row in cpu]),
                   "gpu_p95": percentile_95([row["total"] for row in gpu])})
    result.update({"gpu_" + key: mean(row[key] for row in gpu) for key in GPU_FIELDS})
    return result


def write_table(path, rows):
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="Directory with device-N-Nfps.log files")
    parser.add_argument("--poses", type=int, default=4)
    parser.add_argument("--frames-per-pose", type=int, default=240)
    parser.add_argument("--warmup", type=int, default=40, help="Frames discarded per half-pose")
    parser.add_argument("--tail", type=int, default=4, help="Frames discarded at each half-pose end")
    args = parser.parse_args()
    half = args.frames_per_pose // 2
    if (args.poses <= 0 or args.frames_per_pose % 2 or args.warmup < 0 or
            args.tail < 0 or half <= args.warmup + args.tail):
        parser.error("Invalid pose interval or warmup/tail")
    count = args.poses * args.frames_per_pose
    groups, events = {}, {}
    results = []
    for path in sorted(args.directory.glob("*.log")):
        match = RUN_NAME.fullmatch(path.name)
        if not match:
            continue
        device = f"{match[1]}-{match[3]}"
        cpu, gpu, event = read_run(path, count)
        events.setdefault(device, []).append({
            **event, "first_mesh_upload": cpu[0]["mesh_upload"],
            "first_active": cpu[0]["active"],
            **{"first_" + key: gpu[0][key] for key in EVENT_GPU_FIELDS}})
        for pose in range(args.poses):
            for fine in (0, 1):
                begin = pose * args.frames_per_pose + fine * half
                ids = range(begin + args.warmup, begin + half - args.tail)
                if any(i not in cpu or i not in gpu or cpu[i]["interval"] <= 0 or
                       cpu[i]["fine"] != fine or gpu[i]["fine"] != fine for i in ids):
                    raise ValueError(f"Missing or mismatched sample: {path}, pose {pose}, fine {fine}")
                c = [cpu[i] for i in ids]
                g = [gpu[i] for i in ids]
                results.append({"device": device, "run": path.stem, "pose": pose,
                                "fine": fine, "frames": len(c), **summarize(c, g)})
                for slot in (pose, "all"):
                    a, b = groups.setdefault((device, slot, fine), ([], []))
                    a.extend(c)
                    b.extend(g)
    if not results:
        parser.error("No complete device-N-Nfps.log runs found")
    for (device, pose, fine), (cpu, gpu) in groups.items():
        result = {"device": device, "run": "pooled", "pose": pose, "fine": fine,
                  "frames": len(cpu), **summarize(cpu, gpu)}
        results.append(result)
        if pose == "all" and not fine:
            print(f"{device}: {result['fps']:.2f} FPS, "
                  f"CPU {result['active']:.3f} ms, GPU {result['gpu_total']:.3f} ms, "
                  f"GPU P95 {result['gpu_p95']:.3f} ms")
    write_table(args.directory / "stages.csv", results)
    event_rows = [{"device": device, "runs": len(samples),
                   **{key: mean(row[key] for row in samples) for key in samples[0]}}
                  for device, samples in events.items()]
    write_table(args.directory / "events.csv", event_rows)


if __name__ == "__main__":
    main()
