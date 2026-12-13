#!/usr/bin/env bash
# annotate.sh TITLE COMMAND...: runs COMMAND with its output in the log as usual. When it fails, its error lines and the
# end of its output also become a GitHub annotation, which the checks API shows without downloading the log.
title="$1"
shift
log="$(mktemp)"
"$@" 2>&1 | tee "$log"
status=${PIPESTATUS[0]}
if [ "$status" -ne 0 ]; then
  summary="$({ grep -E 'error:|Error:|ERROR|FAILED|FAIL |undefined reference|Undefined symbols|multiple definition|cannot find|No such file|ld:|ld\.exe|fatal|Assertion|assert |failed|Traceback|exception' "$log" | grep -v '^-- ' | head -80
              echo '--- end of output'
              tail -40 "$log"; } | tr -d '\r' | cut -c1-400)"
  # %, CR and LF are escaped in workflow commands
  summary="${summary//'%'/'%25'}"
  summary="${summary//$'\n'/'%0A'}"
  echo "::error title=${title} failed (exit ${status})::${summary:0:60000}"
fi
rm -f "$log"
exit "$status"
