#!/usr/bin/env python3
"""Summarizes runs of `claude -p --output-format stream-json`: one line per run.

    bench/summarize.py <dir>            # files cli1-stream.jsonl, cli1-wall.txt, vibe1-..., one pair per run
    bench/summarize.py --json <dir>     # the same as JSON

A run's wall time is the seconds between the two numbers in its -wall.txt file;
turns, tool calls, cost and tokens are added up over every `result` event in the
stream (Omavibe may run the agent more than once when it sends failed checks back).
"""
import json
import re
import sys
from pathlib import Path


def summarize(stream: Path, wall: Path) -> dict:
    results, tools = [], 0
    for line in stream.read_text(errors="replace").splitlines():
        try:
            event = json.loads(line)
        except ValueError:
            continue
        if event.get("type") == "assistant":
            tools += sum(1 for b in event["message"]["content"] if b.get("type") == "tool_use")
        elif event.get("type") == "result":
            results.append(event)
    start, end = (float(x) for x in wall.read_text().split()[:2])
    usage = lambda key: sum(r.get("usage", {}).get(key, 0) for r in results)
    return {
        "agent_runs": len(results),
        "wall_s": round(end - start),
        "turns": sum(r.get("num_turns", 0) for r in results),
        "tool_calls": tools,
        "cost_usd": round(sum(r.get("total_cost_usd", 0) for r in results), 3),
        "output_tokens": usage("output_tokens"),
        "cache_read_tokens": usage("cache_read_input_tokens"),
        "cache_write_tokens": usage("cache_creation_input_tokens"),
        "permission_denials": sum(len(r.get("permission_denials", [])) for r in results),
        "errored": any(r.get("is_error") for r in results),
    }


def main() -> None:
    args = [a for a in sys.argv[1:] if a != "--json"]
    if not args:
        sys.exit(__doc__)
    folder = Path(args[0])
    rows = {}
    for stream in sorted(folder.glob("*-stream.jsonl")):
        name = stream.name.removesuffix("-stream.jsonl")
        wall = folder / f"{name}-wall.txt"
        if wall.exists() and re.search(r'"type":\s*"result"', stream.read_text(errors="replace")):
            rows[name] = summarize(stream, wall)
    if "--json" in sys.argv:
        print(json.dumps(rows, indent=2))
        return
    print("run     wall   turns  tools  cost    out tokens  denials")
    for name, r in rows.items():
        print(f"{name:7} {r['wall_s']:4}s  {r['turns']:5}  {r['tool_calls']:5}  ${r['cost_usd']:<6.3f} {r['output_tokens']:10}  {r['permission_denials']:7}")


if __name__ == "__main__":
    main()
