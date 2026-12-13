#!/usr/bin/env bash
# package.sh PLATFORM: installs build/ into dist/NAME, adds the legacy name, archives it, and checks that the binary needs
# nothing but the system's libraries and that the licence notices are there. Writes PKG=NAME to $GITHUB_ENV.
set -euo pipefail
id="$1"
exe=""
case "$id" in windows-*) exe=".exe" ;; esac

version="$(build/dox-validate$exe --version | awk '{print $2}')"
case "${GITHUB_REF:-}" in
  refs/tags/v*)
    label="${GITHUB_REF#refs/tags/}"
    # a release carries the version the binary reports
    if [ "$label" != "v$version" ]; then
      echo "tag $label, but dox-validate --version says $version" >&2
      exit 1
    fi ;;
  *) label="v$version-${GITHUB_SHA:0:8}" ;;
esac
name="dox-validate-$label-$id"
rm -rf "dist/$name"
cmake --install build --prefix "dist/$name"
cp README.md "dist/$name/"
bin="dist/$name/bin/dox-validate$exe"
case "$id" in
  windows-*) cp "$bin" "dist/$name/bin/eqx-validate.exe" ;;
  *) ln -s dox-validate "dist/$name/bin/eqx-validate" ;;
esac

echo "== libraries the binary loads"
case "$id" in
  linux-*)
    ldd "$bin"
    if ldd "$bin" | grep -vE 'linux-vdso|libc\.so|libm\.so|ld-linux|libpthread|libdl\.so|librt\.so'; then
      echo "the binary needs more than the C library" >&2; exit 1
    fi
    echo "newest glibc symbol version: $(objdump -T "$bin" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)" ;;
  windows-*)
    objdump -p "$bin" | grep 'DLL Name'
    if objdump -p "$bin" | grep 'DLL Name' |
       grep -viE 'kernel32|api-ms-win-|ucrtbase|advapi32|shell32|bcrypt|user32|ws2_32|msvcrt|ntdll|crypt32'; then
      echo "the binary needs a DLL Windows does not have" >&2; exit 1
    fi ;;
  macos-*)
    otool -L "$bin"
    if otool -L "$bin" | tail -n +2 | grep -vE '/usr/lib/libSystem|/usr/lib/libc\+\+'; then
      echo "the binary needs a library macOS does not have" >&2; exit 1
    fi
    otool -l "$bin" | grep -A4 LC_BUILD_VERSION | grep -E 'minos|platform' ;;
esac

doc="dist/$name/share/doc/dox_validate"
for f in LICENSE THIRD_PARTY_NOTICES.md third-party/qpdf/LICENSE.txt third-party/pugixml/LICENSE.md \
         third-party/zlib/LICENSE third-party/libjpeg-turbo/README.ijg third-party/libjpeg-turbo/LICENSE.md; do
  test -f "$doc/$f" || { echo "missing licence file $f" >&2; exit 1; }
done
case "$id" in
  windows-*) ls "$doc/third-party" | grep -q mingw-w64 || { echo "missing the MinGW-w64 runtime licences" >&2; exit 1; } ;;
esac
find "$doc" -type f | sort

"$bin" --version
"dist/$name/bin/eqx-validate$exe" --version
# a real validation with the packaged binary (exit 0: passed, 1: findings; anything else is a failure)
set +e
"$bin" --format json tests/corpus/fixtures/annot-trapnet.pdf > smoke.json
code=$?
set -e
if [ "$code" -gt 1 ]; then echo "validating a fixture: exit $code" >&2; exit 1; fi
python3 -c "import json,sys; r=json.load(open('smoke.json')); assert r['processed'], r; print('validated:', r['summary']['result'], r['summary']['rules_evaluated'], 'rules')" ||
  python -c "import json,sys; r=json.load(open('smoke.json')); assert r['processed'], r; print('validated:', r['summary']['result'], r['summary']['rules_evaluated'], 'rules')"
rm -f smoke.json

cd dist
case "$id" in
  windows-*) cmake -E tar cf "$name.zip" --format=zip "$name" ;;
  *) cmake -E tar czf "$name.tar.gz" "$name" ;;
esac
ls -la
echo "PKG=$name" >> "${GITHUB_ENV:-/dev/null}"
