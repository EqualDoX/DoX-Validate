#!/usr/bin/env python3
"""Cross-platform comparison of dox-validate outputs: the same PDFs, every output mode, byte for byte.

  python3 -I bench/platform_reports.py record BINARY --root tests/corpus --out reports-linux.json.gz
  python3 -I bench/platform_reports.py compare reports-linux.json.gz reports-windows.json.gz ...

`record` runs BINARY once per document and mode (the modes of bench/report_diff.py: json, text, any, dedup, ua1rules,
wcagrules, maxloc, textmodel, dump) on every PDF below --root (except the `full/` copy that build_corpus.py makes),
with --root as the working directory and the document given as a relative path with forward slashes: the file name in
the reports is then the same on every system. It stores the exit status, stdout and stderr of every run (compressed).

`compare` compares every record with the first one (the reference): exit status, stdout and stderr of every document
and mode must be identical. Before comparing, only what bench/report_diff.py removes is removed (the time
measurements), and in the --dump debug view the role-map lines are sorted: their order is the iteration order of the
C++ library's hash table (libstdc++ on Linux and Windows, libc++ on macOS), not part of any report. Every difference is
listed with a unified diff; on GitHub Actions the first ones also become annotations. Exit status 1 when anything
differs or a record misses documents of the reference.
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import difflib
import gzip
import hashlib
import json
import os
import platform
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from report_diff import MODES, normalise  # noqa: E402  (same modes, same normalisation as the Linux gate)

ROLEMAP = re.compile(rb"(?:^  rolemap [^\n]*\n)+", re.M)


def canonical(mode: str, out: bytes) -> bytes:
    out = normalise(mode, out)
    if mode == "dump":
        out = ROLEMAP.sub(lambda m: b"".join(sorted(m.group(0).splitlines(keepends=True))), out)
    return out


# The debug views are large (about 850 MB for the test corpus): of them only the digests are kept.
DIGEST_ONLY = {"dump", "textmodel"}


def entry(mode: str, code, out: bytes, err: bytes) -> list:
    """[exit, sha256(stdout), sha256(stderr), stdout text, stderr text]: compared by the digests of the bytes; the text
    (bytes that are not UTF-8 escaped) is kept to show what differs. The whole record is one gzip stream."""
    keep = mode not in DIGEST_ONLY
    return [code, hashlib.sha256(out).hexdigest(), hashlib.sha256(err).hexdigest(),
            out.decode("utf-8", "backslashreplace") if keep else "(digest only)", err.decode("utf-8", "backslashreplace")]


def documents(root: Path) -> list[str]:
    docs = []
    for p in root.rglob("*.pdf"):
        rel = p.relative_to(root)
        if rel.parts[:2] == (".cache", "full"):
            continue
        docs.append(rel.as_posix())
    return sorted(docs)


def record(args):
    root = args.root.resolve()
    binary = str(args.binary.resolve())
    modes = args.modes.split(",")
    docs = documents(root)
    t0 = time.monotonic()

    def job(doc):
        rec = {"doc": doc}
        for m in modes:
            try:
                p = subprocess.run([binary, *MODES[m], doc], cwd=root, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   timeout=args.timeout)
                rec[m] = entry(m, p.returncode, canonical(m, p.stdout), p.stderr)
            except subprocess.TimeoutExpired:
                rec[m] = entry(m, "timeout", b"", b"")
        return rec

    with cf.ThreadPoolExecutor(args.workers) as ex, gzip.open(args.out, "wt", encoding="utf-8") as out:
        out.write(json.dumps({"binary": binary, "platform": args.label or platform.platform(), "machine": platform.machine(),
                              "modes": modes, "documents": len(docs)}) + "\n")
        for i, rec in enumerate(ex.map(job, docs), 1):
            out.write(json.dumps(rec) + "\n")
            if i % 100 == 0:
                print(f"  {i}/{len(docs)} ({time.monotonic() - t0:.0f} s)", file=sys.stderr, flush=True)
    print(f"recorded {len(docs)} documents x {len(modes)} modes in {time.monotonic() - t0:.1f} s -> {args.out}")


def load(path: Path):
    with gzip.open(path, "rt", encoding="utf-8") as f:
        head = json.loads(f.readline())
        return head, {r["doc"]: r for r in map(json.loads, f)}


def lines(mode: str, s: str) -> list[str]:
    if mode not in ("text", "dump"):
        try:
            s = json.dumps(json.loads(s), indent=1, ensure_ascii=False)
        except ValueError:
            pass
    return s.splitlines()


def annotate(kind: str, title: str, msg: str):
    if os.environ.get("GITHUB_ACTIONS"):
        print(f"::{kind} title={title}::{msg}".replace("\n", "%0A"))


def compare(args):
    ref_head, ref = load(args.records[0])
    failed = False
    annotations = 0
    summary = []
    for path in args.records[1:]:
        head, other = load(path)
        name = head["platform"]
        modes = [m for m in ref_head["modes"] if m in head["modes"]]
        missing = sorted(set(ref) - set(other))
        extra = sorted(set(other) - set(ref))
        diffs = []
        for doc in sorted(set(ref) & set(other)):
            for m in modes:
                a, b = ref[doc][m], other[doc][m]
                if a[:3] != b[:3]:
                    diffs.append((doc, m, a, b))
        same = len(set(ref) & set(other)) * len(modes) - len(diffs)
        summary.append(f"{name}: {len(set(ref) & set(other))} documents x {len(modes)} modes, {same} identical, "
                       f"{len(diffs)} different, {len(missing)} missing, {len(extra)} extra")
        if diffs or missing:
            failed = True
        for doc in missing[:20]:
            print(f"MISSING {name}: {doc}")
        for doc, m, a, b in diffs:
            what = [n for n, x, y in zip(("exit", "stdout", "stderr"), a, b) if x != y]
            print(f"DIFF {name} {doc} [{m}] {'+'.join(what)} (exit {a[0]} -> {b[0]})")
            shown = []
            for label, i in (("stdout", 1), ("stderr", 2)):
                if a[i] == b[i]:
                    continue
                d = list(difflib.unified_diff(lines(m, a[i + 2]), lines(m, b[i + 2]),
                                              f"{ref_head['platform']} {label}", f"{name} {label}", lineterm="", n=1))
                shown += d[: args.show]
            for line in shown:
                print("      " + line[:300])
            if annotations < args.annotations:
                annotate("error", f"{name} differs: {doc} [{m}]", "\n".join(x[:200] for x in shown[:12]))
                annotations += 1
    for line in summary:
        print(line)
    annotate("error" if failed else "notice", "cross-platform comparison", "\n".join(
        [f"reference: {ref_head['platform']} ({len(ref)} documents)"] + summary))
    sys.exit(1 if failed else 0)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("record")
    r.add_argument("binary", type=Path)
    r.add_argument("--root", type=Path, required=True)
    r.add_argument("--out", type=Path, required=True)
    r.add_argument("--label", help="platform name in the record (default: platform.platform())")
    r.add_argument("--modes", default=",".join(MODES))
    r.add_argument("--workers", type=int, default=os.cpu_count() or 2)
    r.add_argument("--timeout", type=float, default=600)
    c = sub.add_parser("compare")
    c.add_argument("records", type=Path, nargs="+")
    c.add_argument("--show", type=int, default=30, help="diff lines per difference")
    c.add_argument("--annotations", type=int, default=8)
    a = ap.parse_args()
    if a.cmd == "record":
        record(a)
    else:
        if len(a.records) < 2:
            sys.exit("compare needs a reference record and at least one other")
        compare(a)


if __name__ == "__main__":
    main()
