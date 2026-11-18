"""Generate advertisement pictures for DreamCity's made-up brands with a GPT-Image model.

The endpoint is read from IMAGE_BASE_URL and the key from IMAGE_API_KEY (the process environment, else the
user's environment in the registry). The key is only ever put in the Authorization header: it is never
printed, logged or written anywhere, and any error text is scrubbed of it before it is shown.

Each item of a spec (JSON, see specs/Town.json) is one picture: a subject, a brand's colour, a format (poster,
billboard...) and where the picture leaves room for the brand's words. The style every prompt ends with asks
for no text at all, so the city writes the brand's word itself; an item that says "text" asks for exactly
that text instead, to test how well the model spells. Run it from a folder of its own, outside the plugin:

    python gen_ads.py --spec <plugin>/Tools/Ads/specs/Town.json --model gpt-image-2.6-sunburst --direct --max-calls 10
    python gen_ads.py --spec <plugin>/Tools/Ads/specs/Town.json --model gpt-image-2.6-sunburst --dry-run    # prompts only

What it writes, under --out/<model>/:
    <id>.png        the picture as the model gave it (converted to PNG)
    <id>.json       the prompt sent, the model, the size, how long it took, what the response said of itself
and appends one line per call to --ledger (default out/calls.jsonl): when, model, id, ok, HTTP status,
seconds, bytes, and the usage block if the response has one. An item whose PNG is there already is skipped
unless --force, so a run can be repeated without paying twice.
"""
import argparse
import base64
import io
import json
import os
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from datetime import datetime, timezone

try:
    import winreg
except ImportError:
    winreg = None

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))


def user_env(name):
    value = os.environ.get(name)
    if value:
        return value
    if winreg is None:
        return None
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, "Environment") as key:
            return winreg.QueryValueEx(key, name)[0]
    except OSError:
        return None


class Secret:
    """Holds the key and scrubs it out of any text before that text is shown."""

    def __init__(self, value):
        self._value = value

    def header(self):
        return "Bearer " + self._value

    def scrub(self, text):
        if self._value and text:
            text = text.replace(self._value, "***")
        return text


ZONES = {
    "top": "the upper third of the frame",
    "bottom": "the lower third of the frame",
    "left": "the left half of the frame",
    "right": "the right half of the frame",
    "centre": "a calm band across the middle",
}


def build_prompt(spec, item):
    fmt = spec["formats"][item["format"]]
    words = {
        "colour": item["colour"],
        "colour_name": item.get("colour_name", "its accent colour"),
        "zone": ZONES.get(item.get("zone", "top"), item.get("zone", "top")),
        "format_desc": fmt.get("desc", item["format"]),
    }
    head = spec.get("head", "").format(**words)
    if item.get("text"):
        tail = spec["style_text"].format(text=item["text"], **words)
    else:
        tail = spec["style"].format(**words)
    return " ".join(part for part in (head, item["subject"].strip(), tail) if part)


OPENER = urllib.request.build_opener()


def use_direct():
    """Connect straight to the endpoint, past the system proxy: a local proxy can cut a reply of a few MB short."""
    global OPENER
    OPENER = urllib.request.build_opener(urllib.request.ProxyHandler({}))


def read_all(resp, deadline):
    """The whole body, in chunks; says how far it got if the connection is cut, or if it is still coming at the deadline
    (time.monotonic()): a service that trickles a reply never trips a socket's own timeout, which waits for each read alone."""
    want = resp.headers.get("Content-Length")
    chunks, got = [], 0
    while True:
        if time.monotonic() > deadline:
            raise IOError(f"body still coming after the call's time, {got} of {want or '?'} bytes")
        try:
            chunk = resp.read(1 << 16)
        except Exception as e:  # noqa: BLE001
            raise IOError(f"body cut after {got} of {want or '?'} bytes ({type(e).__name__})") from None
        if not chunk:
            break
        chunks.append(chunk)
        got += len(chunk)
    if want and got != int(want):
        raise IOError(f"body cut after {got} of {want} bytes")
    return b"".join(chunks)


def request_json(url, payload, secret, timeout):
    deadline = time.monotonic() + timeout
    data = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=data,
        method="POST",
        headers={"Authorization": secret.header(), "Content-Type": "application/json"},
    )
    with OPENER.open(req, timeout=timeout) as resp:
        return resp.status, json.loads(read_all(resp, deadline).decode("utf-8"))


def fetch_bytes(url, secret, base_host, timeout):
    deadline = time.monotonic() + timeout
    headers = {}
    # Send the key only to the endpoint's own host, never to wherever a returned URL points.
    if urllib.parse.urlsplit(url).hostname == base_host:
        headers["Authorization"] = secret.header()
    req = urllib.request.Request(url, headers=headers)
    with OPENER.open(req, timeout=timeout) as resp:
        return read_all(resp, deadline)


def call_within(seconds, fn):
    """fn() in a thread of its own, waited on no longer than seconds: what it gives, or TimeoutError. A service that holds
    a connection open and answers nothing never trips a socket's own timeout, which waits for each read alone; the thread
    left waiting is given up, and goes when the run does."""
    box = {}

    def run():
        try:
            box["value"] = fn()
        except BaseException as e:  # noqa: BLE001
            box["error"] = e

    worker = threading.Thread(target=run, daemon=True)
    worker.start()
    worker.join(seconds)
    if worker.is_alive():
        raise TimeoutError(f"no reply within the call's {seconds} s")
    if "error" in box:
        raise box["error"]
    return box["value"]


def save_png(raw, path):
    img = Image.open(io.BytesIO(raw))
    img.load()
    if img.mode not in ("RGB", "RGBA"):
        img = img.convert("RGB")
    img.save(path, "PNG")
    return img.size


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--spec", required=True)
    ap.add_argument("--model", required=True)
    ap.add_argument("--out", default=os.path.join("out", "run"), help="where the pictures go, under the folder it is run in")
    ap.add_argument("--ledger", default=os.path.join("out", "calls.jsonl"), help="one line per call, under the folder it is run in")
    ap.add_argument("--only", default="", help="comma-separated item ids")
    ap.add_argument("--max-calls", type=int, default=0, help="hard cap on paid calls this run (0 = refuse to call)")
    ap.add_argument("--quality", default="", help="passed through as 'quality' when given (low/medium/high)")
    ap.add_argument("--timeout", type=int, default=360, help="seconds one call may take in all, the reply read to its end")
    ap.add_argument("--force", action="store_true", help="generate again even where the PNG is there")
    ap.add_argument("--dry-run", action="store_true", help="print the prompts, call nothing")
    ap.add_argument("--direct", action="store_true", help="bypass the system proxy for the endpoint")
    args = ap.parse_args()
    if args.direct:
        use_direct()

    with open(args.spec, encoding="utf-8") as f:
        spec = json.load(f)
    items = spec["items"]
    if args.only:
        wanted = {s.strip() for s in args.only.split(",") if s.strip()}
        items = [it for it in items if it["id"] in wanted]

    out_dir = os.path.join(args.out, args.model)
    os.makedirs(out_dir, exist_ok=True)

    if args.dry_run:
        for it in items:
            fmt = spec["formats"][it["format"]]
            print(f"--- {it['id']}  [{it['format']} {fmt['size']}]")
            print(build_prompt(spec, it))
        return 0

    base = user_env("IMAGE_BASE_URL")
    key = user_env("IMAGE_API_KEY")
    if not base or not key:
        print("IMAGE_BASE_URL / IMAGE_API_KEY not set", file=sys.stderr)
        return 2
    secret = Secret(key)
    del key
    root = base.rstrip("/")
    endpoint = (root if root.endswith("/v1") else root + "/v1") + "/images/generations"
    base_host = urllib.parse.urlsplit(base).hostname

    calls = 0
    failures = 0
    os.makedirs(os.path.dirname(os.path.abspath(args.ledger)), exist_ok=True)
    for it in items:
        png = os.path.join(out_dir, it["id"] + ".png")
        if os.path.exists(png) and not args.force:
            print(f"skip {it['id']}: already there")
            continue
        if calls >= args.max_calls:
            print(f"stop: --max-calls {args.max_calls} reached")
            break
        fmt = spec["formats"][it["format"]]
        prompt = build_prompt(spec, it)
        payload = {"model": args.model, "prompt": prompt, "n": 1, "size": fmt["size"]}
        if args.quality:
            payload["quality"] = args.quality
        started = time.time()
        record = {
            "time": datetime.now(timezone.utc).isoformat(timespec="seconds"),
            "model": args.model,
            "id": it["id"],
            "size": fmt["size"],
        }
        calls += 1
        # A line before the call too, so a run killed while it waits still leaves the call counted.
        with open(args.ledger, "a", encoding="utf-8") as f:
            f.write(json.dumps(dict(record, phase="start"), ensure_ascii=False) + "\n")
        try:
            status, body = call_within(args.timeout, lambda: request_json(endpoint, payload, secret, args.timeout))
            entry = (body.get("data") or [{}])[0]
            if entry.get("b64_json"):
                raw = base64.b64decode(entry["b64_json"])
            elif entry.get("url"):
                raw = call_within(args.timeout, lambda: fetch_bytes(entry["url"], secret, base_host, args.timeout))
            else:
                raise ValueError("response has neither b64_json nor url: keys " + ",".join(sorted(entry.keys())))
            got = save_png(raw, png)
            seconds = round(time.time() - started, 1)
            record.update(ok=True, http=status, seconds=seconds, bytes=len(raw), got=f"{got[0]}x{got[1]}")
            if "usage" in body:
                record["usage"] = body["usage"]
            side = {
                "id": it["id"],
                "brand": it.get("brand"),
                "word": it.get("word"),
                "category": it.get("category"),
                "colour": it.get("colour"),
                "font": it.get("font"),
                "band": it.get("band"),
                "format": it["format"],
                "zone": it.get("zone"),
                "model": args.model,
                "size_asked": fmt["size"],
                "size_got": record["got"],
                "seconds": seconds,
                "prompt": prompt,
                "revised_prompt": entry.get("revised_prompt"),
                "usage": body.get("usage"),
                "created": body.get("created"),
            }
            with open(os.path.join(out_dir, it["id"] + ".json"), "w", encoding="utf-8") as f:
                json.dump(side, f, ensure_ascii=False, indent=2)
            print(f"ok   {it['id']}: {record['got']} in {seconds}s")
        except urllib.error.HTTPError as e:
            failures += 1
            try:
                text = e.read().decode("utf-8", "replace")
            except Exception:  # noqa: BLE001
                text = ""
            record.update(ok=False, http=e.code, seconds=round(time.time() - started, 1), error=secret.scrub(text)[:400])
            print(f"FAIL {it['id']}: HTTP {e.code} {secret.scrub(text)[:300]}")
        except Exception as e:  # noqa: BLE001
            failures += 1
            msg = secret.scrub(f"{type(e).__name__}: {e}")[:400]
            record.update(ok=False, seconds=round(time.time() - started, 1), error=msg)
            print(f"FAIL {it['id']}: {msg}")
        with open(args.ledger, "a", encoding="utf-8") as f:
            f.write(json.dumps(record, ensure_ascii=False) + "\n")
    print(f"calls {calls}, failures {failures}")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
