#!/usr/bin/env bash
# Temporary diagnosis of two Windows-only test failures; prints its findings as warnings (annotations).
set -u
bin=build/dox-validate.exe
note() {   # note TITLE FILE: the file's content as one warning annotation
  local s
  s="$(tr -d '\r' < "$2" | cut -c1-300 | head -150)"
  s="${s//'%'/'%25'}"
  s="${s//$'\n'/'%0A'}"
  echo "::warning title=$1::${s:0:60000}"
}

"$bin" --format json tests/corpus/fixtures/font-not-embedded.pdf > fne.json 2> fne.err
python -c "
import json
r = json.load(open('fne.json'))
print('result', r['summary']['result'], 'exit', r['summary']['exit_code'])
print('diagnostics', r['diagnostics'])
print('incomplete', r['rules_incomplete'] if isinstance(r['rules_incomplete'], list) else r['rules_incomplete'])
for f in r['findings']:
    if f.get('kind') not in ('violation',):
        print('finding', f.get('rule'), f.get('kind'), str(f.get('locations', ''))[:200])
" > fne.txt 2>&1
cat fne.err >> fne.txt
note "font-not-embedded on Windows" fne.txt

python - <<'EOF'
import sys, zlib
from pathlib import Path
sys.path.insert(0, "tests")
data = zlib.compress(b"\0" * (400 << 20), 9)
objs = [b"<</Type/Catalog/Pages 2 0 R>>", b"<</Type/Pages/Kids[3 0 R]/Count 1>>",
        b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents 4 0 R>>",
        b"<</Length %d/Filter/FlateDecode>>stream\n" % len(data) + data + b"\nendstream"]
out, offsets = bytearray(b"%PDF-1.7\n"), []
for i, o in enumerate(objs, 1):
    offsets.append(len(out))
    out += b"%d 0 obj\n" % i + o + b"\nendobj\n"
xref = len(out)
out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
for o in offsets:
    out += b"%010d 00000 n \n" % o
out += b"trailer\n<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, xref)
Path("bomb.pdf").write_bytes(bytes(out))
EOF
"$bin" --format json --max-memory-mb 64 bomb.pdf > bomb.json 2> bomb.err
echo "exit $?" >> bomb.err
printf '%s\n' 'set pagination off' 'set print thread-events off' 'catch throw' 'commands' 'bt 25' 'continue' 'end' \
    'break _ZSt9terminatev' 'break abort' 'run' 'bt 60' > gdb.cmd
gdb -batch -x gdb.cmd --args "$bin" --format json --max-memory-mb 64 bomb.pdf > gdb.txt 2>&1
grep -v '^\[New Thread\|^\[Thread' gdb.txt | grep -v '^$' > gdb2.txt
cat bomb.err gdb2.txt > bomb.txt
note "memory limit on Windows" bomb.txt
exit 0
