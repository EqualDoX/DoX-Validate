# DoX-Validate

**The EqualDoX PDF Validator**: a native command-line tool for automated PDF accessibility checks.

`dox-validate` checks a PDF against PDF/UA-1, PDF/UA-2, WTPDF 1.0 and WCAG 2.0/2.1/2.2 in a single pass. It
reports every machine-checkable violation with its page, object and rule, and it lists what a person still has to
evaluate. It is developed by [EqualDoX](https://equaldox.de).

```console
$ dox-validate report.pdf
report.pdf
  PDF 1.7, 1 page(s), tagged, 2.0 ms
  Result (pdfua-1, wcag-2.1-AA): ERRORS FOUND - failing: pdfua-1, wcag-2.1-AA (8 rule(s) with errors, 0 with warnings in all targets)
  Assessments (automated checks only; manual evaluation is always required):
    pdfua-1                    fail                             failed 4, warnings 0, unevaluated 0, manual 54
    pdfua-2                    fail                             failed 3, warnings 0, unevaluated 0, manual 45
    wtpdf-1.0-accessibility    fail                             failed 3, warnings 0, unevaluated 0, manual 1
    wcag-2.1-AA                fail                             failed 3, warnings 0, unevaluated 0, manual 50
    wcag-2.2-AA                fail                             failed 3, warnings 0, unevaluated 0, manual 55
  ...
```

## Performance Benchmarks

DoX-Validate was measured against four other PDF/UA validators that run unattended on Linux: VellumPdf, cpdf,
outloud and veraPDF. Every tool validated the same 204 PDFs of 1 to 4,215 pages, each in its own process and five
times, on the same eight CPUs. The PDFs are the repository's test corpus plus 58 public documents added to cover
every size range. The lines show the median per page-count interval; the shaded bands show the interquartile range
over the documents of an interval.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/charts/validation-time-dark.svg">
  <img alt="Line chart: validation time by PDF page count, log scales. DoX-Validate has the lowest median time in every page-count interval, from 1.7 ms for one-page PDFs to 0.35 s for PDFs of 1,000 pages and more. VellumPdf and cpdf take 2 to 7 times as long, outloud and veraPDF 12 to 370 times." src="docs/charts/validation-time-light.svg" width="100%">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/charts/peak-memory-dark.svg">
  <img alt="Line chart: peak memory by PDF page count, log scales. DoX-Validate has the lowest median peak memory in every page-count interval, from 8 MB to 37 MB. VellumPdf and cpdf use 13 to 181 MB, outloud 78 to 260 MB, veraPDF 237 MB to 1.8 GB." src="docs/charts/peak-memory-light.svg" width="100%">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/charts/summary-dark.svg">
  <img alt="Summary chart: median time for small, medium and large PDFs, throughput, and median and maximum peak memory per tool. The values are in the table below." src="docs/charts/summary-light.svg" width="100%">
</picture>

| measured on the same 204 PDFs | DoX-Validate | VellumPdf 2.3.3 | cpdf 2.9.3 | outloud 0.2.1 | veraPDF 1.30.4 |
|---|---|---|---|---|---|
| median time, small PDFs (≤ 10 pages, 131) | **1.7 ms** | 3.4 ms | 5.2 ms | 301 ms | 618 ms |
| median time, medium PDFs (11–299 pages, 49) | **40 ms** | 202 ms | 121 ms | 781 ms | 1.2 s |
| median time, large PDFs (≥ 300 pages, 24) | **254 ms** | 1.3 s | 1.0 s | 3.4 s | 2.8 s |
| throughput, one process per PDF | **2,562 pages/s** | 417 pages/s | 612 pages/s | 143 pages/s | 131 pages/s |
| peak memory, median / maximum | **8.3 MB / 182 MB** | 15 MB / 240 MB | 13 MB / 1,161 MB | 78 MB / 537 MB | 240 MB / 5,164 MB |

How to read these results:

- **Per interval and per document.** DoX-Validate has the lowest median time and the lowest median memory in every
  page-count interval. On single documents it is not always first: VellumPdf was faster on one 26-page paper (78 ms
  against 81 ms) and used less memory on one generated 2,000-page document (114 MB against 127 MB).
- **The figures are for the static build** (`-DDOX_STATIC_DEPS=ON`, see [Installation](#installation)). The default
  build with the distribution's shared libqpdf (the dashed line) spends about 2 ms per process loading libqpdf's
  dependencies. On small PDFs it takes 3.8 ms against VellumPdf's 3.4 ms, and uses 16 MB against 13 to 15 MB for
  VellumPdf and cpdf. From 20 pages on it is 5 to 11 % slower than the static build.
- **The tools check different things.** Every DoX-Validate run evaluates its full catalogue: PDF/UA-1, PDF/UA-2,
  WTPDF, the PAC-equivalent checks and WCAG. VellumPdf, outloud and veraPDF (`-f ua1`) check PDF/UA-1, cpdf part of
  it. Speed is not accuracy: on veraPDF's PDF/UA-1 test suite, DoX-Validate detected 144 of 156 failing files and
  flagged none of 140 passing ones (VellumPdf: 128 and 20, outloud: 76 and 33; see
  [tests/corpus/CORRECTNESS.md](tests/corpus/CORRECTNESS.md)).
- **Left out:** 14 of 218 documents, because not every tool processed them. They are broken or encrypted test files,
  three LibreOffice documents on which cpdf reached the 120 s limit, one budget volume that veraPDF refused, and one
  damaged CDC report that DoX-Validate validated only as reconstructed, with every rule incomplete.
- **Not benchmarked for speed:** PAC, a Windows-only program without a command-line interface. Its detection quality
  on veraPDF's PDF/UA-1 test suite was measured: see
  [bench/results/pac-ua1-2026-11-16](bench/results/pac-ua1-2026-11-16/README.md). Other tools that were checked and
  excluded are listed in the benchmark documentation.

Method, environment, every measurement, the worst cases, and how to repeat the runs and redraw the charts:
[docs/BENCHMARKS.md](docs/BENCHMARKS.md#charts-validation-time-and-memory-by-page-count). Scripts and raw data:
[`bench/`](bench/README.md).

## Features

- **2009 rules, one pass.** The rules reproduce the machine-checkable checks of veraPDF 1.30.2 (PDF/UA-1, PDF/UA-2
  with ISO/TS 32005, WTPDF 1.0) and of PAC 2026 (PDF/UA, WCAG and Quality checks). EqualDoX adds its own WCAG colour
  contrast checks. Neither veraPDF nor PAC is run or needed.
- **Parse once, check everything.** The file is parsed once, the structure tree is built once, and every content
  stream is interpreted once. All rule modules share these models.
- **13 independent assessments.** PDF/UA-1, PDF/UA-2, WTPDF accessibility and reuse, and WCAG 2.0/2.1/2.2 at
  levels A/AA/AAA are assessed separately, plus 18 combined PDF/UA + WCAG statements.
- **Honest results.** A target is `fail`, `incomplete` or `automated_pass_manual_required`, never "pass". Content
  that could not be read or decided makes a target `incomplete` rather than passing it. Each target lists the
  requirements that need human evaluation.
- **Actionable findings.** Each finding has a stable rule id, the standard clause or WCAG success criterion, the
  reference checks it stands for, and its locations (page, PDF object, detail).
- **Built for automation.** Versioned JSON output ([`eqx-validator-output/1`](docs/JSON_OUTPUT.md)), JSON Lines for
  batches, and meaningful exit codes.
- **Parallel and bounded.** Many files are validated in parallel (`--jobs`). Memory limits per file and limits on
  decoded streams and interpreter work keep pathological files in check.
- **Robust on damaged files.** Files that qpdf can repair are validated as reconstructed. The repair is reported,
  and such a file never reaches an automated pass.
- **Local.** One native binary that reads the file and writes a report. No network access, no external
  processes.

## Installation

`dox-validate` runs natively on **Linux x86_64**, **Windows x86_64** and **macOS** (Apple silicon and Intel). Every
platform reports the same findings for the same file: continuous integration builds and tests each one natively and
compares their reports on the whole test corpus byte for byte (`.github/workflows/ci.yml`).

### Ready-made binaries

Each package holds `dox-validate`, the legacy name `eqx-validate`, and the licence notices in `share/doc/dox_validate/`.
It needs nothing but the operating system: qpdf, pugixml, zlib, libjpeg-turbo and the C++ runtime are linked in.
Packages of tagged versions are attached to the [GitHub releases](https://github.com/EqualDoX/DoX-Validate/releases);
every CI run keeps them as workflow artifacts (`package-<platform>`).

| Platform | Package | Requires |
|---|---|---|
| Linux x86_64 | `dox-validate-VERSION-linux-x86_64.tar.gz` | glibc 2.28 or newer (Debian 10, Ubuntu 18.10, RHEL 8 and later) |
| Windows x86_64 | `dox-validate-VERSION-windows-x86_64.zip` | Windows 10 or newer |
| macOS Apple silicon | `dox-validate-VERSION-macos-arm64.tar.gz` | macOS 11 or newer |
| macOS Intel | `dox-validate-VERSION-macos-x86_64.tar.gz` | macOS 11 or newer |

```console
$ tar -xzf dox-validate-VERSION-linux-x86_64.tar.gz          # Linux, macOS
$ dox-validate-VERSION-linux-x86_64/bin/dox-validate --version
```

```powershell
PS> Expand-Archive dox-validate-VERSION-windows-x86_64.zip -DestinationPath .
PS> .\dox-validate-VERSION-windows-x86_64\bin\dox-validate.exe report.pdf
```

The binaries are not code-signed. macOS quarantines a file downloaded with a browser: remove the attribute once with
`xattr -dr com.apple.quarantine dox-validate-VERSION-macos-*`. Windows SmartScreen may ask for confirmation on the first
start. Put `bin/` on the `PATH` or call the program with its path.

### Building from source

**Linux.** Requirements: a C++20 compiler (GCC 14 or newer), CMake ≥ 3.20, Ninja (or Make), pkg-config, Python 3 (build
time only), and the development packages of **qpdf ≥ 12**, pugixml and zlib.

| Distribution | Command |
|---|---|
| Arch Linux | `sudo pacman -S --needed base-devel cmake ninja python qpdf pugixml zlib` |
| Debian 13+, Ubuntu 25.10+ | `sudo apt install build-essential cmake ninja-build pkg-config python3 libqpdf-dev libpugixml-dev zlib1g-dev` |
| Fedora 43+ | `sudo dnf install gcc-c++ cmake ninja-build pkgconf-pkg-config python3 qpdf-devel pugixml-devel zlib-devel` |

Older releases (Debian 12, Ubuntu 24.04, Fedora 42) ship qpdf 11. On those systems use the static build below, or build
[qpdf](https://github.com/qpdf/qpdf) 12 from source first.

```console
$ git clone https://github.com/EqualDoX/DoX-Validate.git
$ cd DoX-Validate
$ cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
$ ninja -C build
$ sudo cmake --install build          # installs dox-validate to /usr/local/bin
```

Use `cmake --install build --prefix ~/.local` to install without root, or run `build/dox-validate` directly.

**Faster start-up: the static build.** A distribution's shared libqpdf brings GnuTLS, OpenSSL and their libraries
into every process, which costs about 2 ms at start, more than a small document takes to validate. Where that
matters (many small files, one process each), configure with

```console
$ cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDOX_STATIC_DEPS=ON
```

This downloads the release archives of qpdf 12.4.2 and pugixml 1.16 at configure time, checks them against pinned
SHA-256 values, and links them and the C++ runtime statically (the static libstdc++ is part of GCC on Arch and
Debian; Fedora needs `libstdc++-static`). It needs the development packages of libjpeg and zlib instead of those of
qpdf and pugixml. The reports are the same as those of the default build. See
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#shared-or-static-dependencies). Adding `-DDOX_BUNDLED_CODECS=ON` also builds
zlib 1.4 and libjpeg-turbo 3.2.1 from pinned sources (libjpeg-turbo needs [NASM](https://nasm.us) on x86_64): the
binary then needs only libc, as the Linux release package does.

**Windows** (native, no WSL). Build with MinGW-w64 GCC in the [MSYS2](https://www.msys2.org) UCRT64 environment; MSVC is
not supported. In the *MSYS2 UCRT64* shell:

```console
$ pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja \
      mingw-w64-ucrt-x86_64-nasm mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-python
$ cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
$ ninja -C build
```

**macOS** (Xcode command line tools and [Homebrew](https://brew.sh)):

```console
$ brew install cmake ninja nasm pkgconf
$ cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
$ ninja -C build
```

On Windows and macOS `DOX_STATIC_DEPS` and `DOX_BUNDLED_CODECS` are on by default: the configure step downloads the
pinned archives of qpdf, pugixml, zlib and libjpeg-turbo (or uses them from `build/deps/` for an offline build) and the
result is self-contained. `cmake --install build --prefix DIR` installs the program and the licence notices.

**What differs between the platforms.** Nothing in the reports. `--max-memory-mb` is enforced on every platform with
what it offers: an address-space limit (`RLIMIT_AS`) on Linux, a job object's limit of committed memory on Windows,
and a count of the heap and the validation stacks on macOS (which does not enforce `RLIMIT_AS`); in each case what does
not fit is reported as not processed or incomplete. On Windows the legacy name is a copy, `eqx-validate.exe`. In the
`--dump` debug view the role-map lines follow the C++ library's hash order, which differs on macOS.

## Usage

```console
$ dox-validate report.pdf                         # text report
$ dox-validate -v report.pdf                      # all 13 targets and every stored location
$ dox-validate --format json --pretty report.pdf  # full JSON report
$ dox-validate --json --jobs 8 *.pdf > out.jsonl  # many files in parallel, one JSON object per line
$ dox-validate --target pdfua-2,wcag-2.2-AA report.pdf   # let these targets decide the result
$ dox-validate --rules EQX-WCAG- report.pdf       # only the rules with this id prefix
$ dox-validate --list-rules                       # rule catalogue: id, severity, module, title
```

The text report lists the findings with their locations:

```console
$ dox-validate report.pdf
  ...
  Findings: 8 rule(s) failed (8 error, 0 warning)
    [error] EQX-PACQ-FailOutlineIsNotPresentDespiteHeadings  The document has headings but no bookmarks
        at obj 1 0: headings present, no document outline items
    [error] EQX-UA1-5-1  XMP metadata must contain the PDF/UA identification schema
        at obj 1 0: PAC: XMP metadata missing
  ...
    [error] EQX-UA1-7.21.4.1-1  Fonts used for rendering must be embedded
        at page 1 obj 4 0: font Helvetica is not embedded
  ...
```

**What decides the result.** Every target is always evaluated and reported. The overall result and the exit
status, however, are decided by a few *deciding targets*, chosen with `--target`:

- `auto` (the default): the PDF/UA part the document declares in its XMP metadata (`pdfuaid:part` 2 means
  `pdfua-2`; otherwise `pdfua-1`), plus `wcag-2.1-AA`, the WCAG level EN 301 549 V3.2.1 references.
- A comma-separated list of targets, e.g. `--target pdfua-2,wcag-2.2-AA`.
- `any`: every error-severity finding counts, whatever target it concerns. This is the default with `--rules`.

`--target` never changes findings or assessments. A document can only conform to one PDF/UA part, so under
`auto` the requirements of the other part do not decide the result. In this example, the document declares
PDF/UA-1 and the automated checks find no failure for its deciding targets, while the PDF/UA-2 and WTPDF targets
fail:

```console
$ dox-validate hello.pdf
hello.pdf
  PDF 1.7, 1 page(s), tagged, 2.2 ms
  Result (pdfua-1, wcag-2.1-AA): NO ERRORS FOUND - automated checks only; manual evaluation is still required (5 rule(s) with errors, 1 with warnings in all targets)
  Assessments (automated checks only; manual evaluation is always required):
    pdfua-1                    automated_pass_manual_required   failed 0, warnings 0, unevaluated 0, manual 54
    pdfua-2                    fail                             failed 3, warnings 0, unevaluated 0, manual 45
    wtpdf-1.0-accessibility    fail                             failed 2, warnings 0, unevaluated 0, manual 1
    wcag-2.1-AA                automated_pass_manual_required   failed 0, warnings 0, unevaluated 0, manual 50
    wcag-2.2-AA                automated_pass_manual_required   failed 0, warnings 0, unevaluated 0, manual 55
  ...
$ echo $?
0
```

**Exit status** (with several files, the highest value over all files):

| Code | Meaning |
|---:|---|
| 0 | every file processed; no deciding target fails, and each was fully evaluated (warnings never fail; manual evaluation is still required) |
| 1 | a deciding target fails (with `--target any`: any error-severity finding) |
| 2 | a file could not be processed, or a deciding target could not be fully evaluated (with `any`: a required rule) |
| 3 | usage error |
| 4 | the report could not be written |

Reports go to stdout and diagnostics to stderr. `dox-validate --help` lists all options, including the limits
`--max-memory-mb`, `--max-pages` and `--max-locations`.

## JSON output

`--format json` writes one self-describing object per file. The excerpt below shows one of 8 findings and two of
13 targets. Some fields are omitted, and values ending in `…` are shortened.

```json
{
  "schema": "eqx-validator-output/1",
  "input": { "path": "report.pdf", "sha256": "5b165c19…", "bytes": 1083, "pdf_version": "1.7", "pages": 1, "tagged": true, "pdfua_part": null },
  "processed": true,
  "summary": {
    "result": "errors_found", "exit_code": 1,
    "basis": "auto", "targets": ["pdfua-1", "wcag-2.1-AA"], "failed_targets": ["pdfua-1", "wcag-2.1-AA"], "incomplete_targets": [],
    "error_rules": 8, "warning_rules": 0, "rules_evaluated": 2009, "rules_incomplete": 0
  },
  "findings": [
    {
      "rule": "EQX-UA1-7.21.4.1-1",
      "severity": "error",
      "kind": "violation",
      "title": "Fonts used for rendering must be embedded",
      "module": "fonts",
      "occurrences": 1,
      "locations": [ { "page": 1, "obj": "4 0", "detail": "font Helvetica is not embedded" } ]
    }
  ],
  "assessments": {
    "pdfua-1":     { "status": "fail", "failed_rules": ["EQX-UA1-5-1", "EQX-UA1-7.1-8", "EQX-UA1-7.1-9", "EQX-UA1-7.21.4.1-1"], "manual_required": ["MH-01-001", "…"] },
    "wcag-2.1-AA": { "status": "fail", "failed_rules": ["EQX-UA1-7.1-8", "EQX-UA1-7.1-9", "EQX-UA1-7.21.4.1-1"], "manual_required": ["WCAG-1.1.1", "…"] },
    "pdfua-1+wcag-2.1-AA": { "status": "neither", "meaning": "both targets fail" }
  }
}
```

The output is easy to process with standard tools:

```console
$ dox-validate --json report.pdf | jq -r '.findings[] | "\(.severity)\t\(.rule)\t\(.occurrences)"'
error	EQX-PACQ-FailOutlineIsNotPresentDespiteHeadings	1
error	EQX-UA1-5-1	1
...
```

Every field, the versioning policy and the relation between `summary` and the exit status are described in
[docs/JSON_OUTPUT.md](docs/JSON_OUTPUT.md). A JSON Schema is in
[`schema/eqx-validator-output-1.schema.json`](schema/eqx-validator-output-1.schema.json).

## Standards coverage and its limits

| Target | Rule ids | Basis |
|---|---|---|
| PDF/UA-1 (ISO 14289-1) | `EQX-UA1-*`, `EQX-PAC-*` | veraPDF 1.30.2 `ua1` profile, PAC 2026 PDF/UA checks (Matterhorn Protocol) |
| PDF/UA-2 (ISO 14289-2) | `EQX-UA2-*`, `EQX-TS32005-*` | veraPDF 1.30.2 `ua2` profile, including ISO/TS 32005 structure rules |
| WTPDF 1.0 accessibility / reuse | `EQX-WTPDF-*`, `EQX-UA2-*`, `EQX-TS32005-*` | veraPDF 1.30.2 `wt1a` / `wt1r` profiles |
| WCAG 2.0 / 2.1 / 2.2, A / AA / AAA | rules mapped to success criteria, `EQX-WCAG-*` | PAC 2026 WCAG checks, the criteria mappings of the rules above, EqualDoX colour checks |

PAC-derived rules apply to PDF up to 1.7, as PAC defines them, and are reported as not applicable on PDF 2.0.
EN 301 549 V3.2.1 chapter 10 applies WCAG 2.1 A/AA to documents, so the `wcag-2.1-AA` target is the relevant one
for it.

**Automated validation cannot prove accessibility.** No WCAG success criterion can be fully decided by a machine,
and many PDF/UA requirements need human judgement. Examples are whether alternative text is meaningful, whether
the reading order is logical, and whether content is correctly marked as an artifact. A report without failures
therefore shows that the automated checks found no violation. It is not proof of conformance with PDF/UA, WCAG or
EN 301 549, nor of compliance with any law. Each report lists the requirements still to be evaluated by a person
(`manual_required`).

Per-target rule counts, the assessment model and what is not covered: [docs/STANDARDS.md](docs/STANDARDS.md).

## Testing

```console
$ ctest --test-dir build              # or: build/eqx-unit-tests
$ build/dox-validate --self-check     # every catalogue rule has exactly one evaluating module
```

The unit tests need no external tools. The test corpus and the end-to-end test suite are described in
[tests/README.md](tests/README.md). `bench/platform_reports.py` records the outputs of a binary for every test document
in every output mode and compares such records between platforms; CI runs it on every push.

## Documentation

| Document | Content |
|---|---|
| [docs/JSON_OUTPUT.md](docs/JSON_OUTPUT.md) | the `eqx-validator-output/1` format |
| [docs/STANDARDS.md](docs/STANDARDS.md) | coverage per standard, assessment model, limits of automated validation |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | pipeline, modules, memory and parallelism, developing rules |
| [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) | third-party data, code and libraries |
| [CITATION.cff](CITATION.cff) | citation metadata |

## How to cite

If you use DoX-Validate in a scientific publication, cite it as shown under [License](#license) or use "Cite this
repository" on GitHub, which reads [CITATION.cff](CITATION.cff).

## License

DoX-Validate is licensed under the **EqualDoX Attribution License 1.0** (SPDX:
`LicenseRef-EqualDoX-Attribution-1.0`). It is a custom license, not an OSI-approved open-source license, and it is
not compatible with the GPL.

- **Free use.** Private, internal, academic and commercial use are permitted free of charge and without prior
  permission. You may modify and redistribute DoX-Validate, integrate it into proprietary applications and use it
  in commercial services, including SaaS.
- **Attribution for public products and services.** If you distribute a product that contains DoX-Validate, or
  provide a publicly accessible service that uses it, you must provide a reasonably accessible attribution that
  contains `https://equaldox.de`, for example in the documentation, acknowledgements or legal notices. It need not
  appear on every page. Use a functional link where links are supported; in media without clickable links
  (print, command-line output, plain text) the written-out URL is sufficient. Naming EqualDoX without the URL is
  not enough. Example: `Uses DoX-Validate by EqualDoX: https://equaldox.de`.
- **Internal use needs no attribution.** This includes use within your own organisation and its affiliated
  companies, and work as a contractor for a single customer's internal operations.
- **Citation in scientific publications.** If published research results were obtained using DoX-Validate, the
  publication must cite it, identifying Matthis Ehrhardt as the author, DoX-Validate as the software, EqualDoX as
  the developing organisation and the repository. Any conventional citation style may be used, for example:

  > Ehrhardt, Matthis. (2026). *DoX-Validate: PDF Accessibility Validator*. EqualDoX.
  > https://github.com/EqualDoX/DoX-Validate

  Citation metadata is in [CITATION.cff](CITATION.cff) ("Cite this repository" on GitHub). Research without a
  publication requires no citation.
- **Third-party components keep their own licenses** and are not subject to the attribution and citation
  requirements: the font parsers in `src/fonts/` (translated from veraPDF) are under the MPL-2.0; smaller parts are
  under BSD-3-Clause, Apache-2.0 and CC BY 4.0, and some data and test files under the W3C Document License, CC0 1.0
  and the SIL OFL 1.1. Each such file or part is marked and listed in
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), which also says where each license text is (mostly in
  [LICENSES/](LICENSES)). Binary distributions must include `THIRD_PARTY_NOTICES.md` and `LICENSES/` (installed by
  `cmake --install`).

The full terms, including warranty, liability and governing law, are in [LICENSE](LICENSE). This summary does not
replace them.

## About EqualDoX

DoX-Validate is developed and maintained by [EqualDoX](https://equaldox.de). The prefix `EQX` in rule ids and in
the output schema name stands for EqualDoX.
