#!/bin/bash
# SPDX-FileCopyrightText: 2026 EvangeYu
# SPDX-License-Identifier: MIT
# Starts the packaged app once for each command. When it fails, what it printed, where it crashed and
# what it was linked to appear on the summary page of the run, which can be read without an account.
program="$1/Contents/MacOS/PinDesk"
shift

report() {  # title; text on standard input
    local text
    text=$(head -c 3500)
    text=${text//'%'/%25}
    text=${text//$'\r'/}
    echo "::error title=$1::${text//$'\n'/%0A}"
}

for command in "$@"; do
    output=$("$program" "$command" 2>&1)
    code=$?
    echo "$output"
    [ $code = 0 ] && continue

    echo "ended with code $code: ${output:-(no output)}" | report "PinDesk $command"
    QT_DEBUG_PLUGINS=1 "$program" "$command" 2>&1 | tail -n 25 | report "PinDesk $command with QT_DEBUG_PLUGINS"
    sleep 10  # macOS writes the crash report in its own time
    crash=$(ls -t ~/Library/Logs/DiagnosticReports/PinDesk*.ips 2>/dev/null | head -n 1)
    if [ -n "$crash" ]; then
        python3 - "$crash" <<'PYTHON' | report "Crash report"
import json, sys
report = json.loads(open(sys.argv[1]).read().split("\n", 1)[1])
print(json.dumps({k: report.get(k) for k in ("exception", "termination", "asi")}))
def show(frames):
    for frame in frames[:30]:
        print(report["usedImages"][frame["imageIndex"]].get("name", "?"), frame.get("symbol", hex(frame["imageOffset"])))
if report.get("lastExceptionBacktrace"):
    print("exception thrown at:")
    show(report["lastExceptionBacktrace"])
print("crashed thread:")
show(report["threads"][report.get("faultingThread", 0)]["frames"])
PYTHON
    fi
    { otool -L "$program"; otool -l "$program" | grep -A2 LC_RPATH; ls "$(dirname "$program")/../Frameworks" "$(dirname "$program")/../PlugIns"; } 2>&1 \
        | report "Libraries of the app"
    exit 1
done
