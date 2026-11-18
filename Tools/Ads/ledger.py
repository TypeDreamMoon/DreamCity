"""Sums out/calls.jsonl: calls, successes, failures, seconds and tokens per model. Run: python ledger.py [path] < /dev/null

gen_ads.py writes a "start" line before each call and a result line after it. A start with no result after it (the
run was killed while it waited) is a call whose outcome is unknown; lines written before start lines existed count
as one call each.
"""
import json
import os
import sys
from collections import defaultdict

path = sys.argv[1] if len(sys.argv) > 1 else os.path.join("out", "calls.jsonl")
rows = [json.loads(line) for line in open(path, encoding="utf-8") if line.strip()]
by = defaultdict(lambda: {"ok": 0, "fail": 0, "unknown": 0, "seconds_ok": [], "image_tokens": 0, "text_tokens": 0, "notes": []})
open_starts = defaultdict(int)
for r in rows:
    key = (r["model"], r["id"], r["time"])
    m = by[r["model"]]
    if r.get("phase") == "start":
        open_starts[key] += 1
        continue
    if open_starts.get(key):
        open_starts[key] -= 1
    if r.get("ok"):
        m["ok"] += 1
        m["seconds_ok"].append(r.get("seconds", 0))
        u = r.get("usage") or {}
        m["image_tokens"] += (u.get("output_tokens_details") or {}).get("image_tokens", 0)
        m["text_tokens"] += (u.get("input_tokens_details") or {}).get("text_tokens", 0)
    else:
        m["fail"] += 1
        m["notes"].append(f"fail {r['id']}: {r.get('error', '')[:100]}")
for (model, item, when), n in open_starts.items():
    if n:
        by[model]["unknown"] += n
        by[model]["notes"].append(f"no reply recorded {item} (started {when})")
total = 0
for model, m in sorted(by.items()):
    s = sorted(m["seconds_ok"])
    med = s[len(s) // 2] if s else 0
    calls = m["ok"] + m["fail"] + m["unknown"]
    total += calls
    print(f"{model}: {calls} calls, {m['ok']} ok, {m['fail']} failed, {m['unknown']} unknown; ok seconds median {med}, max {max(s) if s else 0}; "
          f"output image tokens {m['image_tokens']}, prompt text tokens {m['text_tokens']}")
    for note in m["notes"]:
        print("   ", note)
print("total calls", total)
