#!/usr/bin/env bash
# Full offline QA for one plugin: preset lint -> render every preset -> objective analysis ->
# randomized stress test -> bus layouts -> UI snapshot -> automation from the editor -> (optional) pluginval.
#
#   tools/qa/run_qa.sh SubGrit                 # uses ./build, writes qa-out/SubGrit/
#   BUILD_DIR=build-ci PLUGINVAL=/path/to/pluginval tools/qa/run_qa.sh SubGrit
#
# Exit code is non-zero if anything fails, so CI can gate on it.
set -euo pipefail

PLUGIN="${1:?usage: run_qa.sh <PluginName>}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
OUT="${QA_OUT:-$ROOT/qa-out/$PLUGIN}"
HARNESS="$BUILD_DIR/plugins/$PLUGIN/${PLUGIN}_Harness_artefacts/Release/${PLUGIN}_Harness"
VST3="$BUILD_DIR/plugins/$PLUGIN/${PLUGIN}_artefacts/Release/VST3/$PLUGIN.vst3"
QA_JSON="$ROOT/plugins/$PLUGIN/qa.json"

[[ -x "$HARNESS" ]] || { echo "harness not built: $HARNESS (cmake --build build --target ${PLUGIN}_Harness)"; exit 1; }
mkdir -p "$OUT"

cfg() { python3 -c "import json,sys; d=json.load(open('$QA_JSON')) if __import__('os').path.exists('$QA_JSON') else {}; v=d.get('$1', '$2'); print(','.join(v) if isinstance(v, list) else v)"; }

echo "== preset lint"
if [[ -d "$ROOT/plugins/$PLUGIN/Presets" ]]; then
    python3 "$ROOT/tools/qa/preset_lint.py" "$HARNESS" "$ROOT/plugins/$PLUGIN/Presets" --categories "$(cfg categories '')" --max-description "$(cfg maxDescription 0)"
fi

echo "== render all presets"
"$HARNESS" render-all --outdir "$OUT/renders" --phrase "$(cfg phrase demo)" --passes "$(cfg passes 1)" > "$OUT/render.log"

echo "== analyze"
python3 "$ROOT/tools/qa/analyze.py" "$OUT/renders" --sheet \
    --target-lufs "$(cfg targetLufs -9.5)" --tolerance "$(cfg toleranceLu 1.5)" --similar "$(cfg similarBelow 0.2)" \
    | tee "$OUT/analysis.txt"
# analyze.py exits non-zero on hard failures (NaN, overs, DC, non-mono sub); also fail on loudness/similarity.
if grep -qE "loudness|TOO SIMILAR" "$OUT/analysis.txt"; then
    echo "QA: loudness or similarity check failed (see $OUT/analysis.txt)"; exit 1
fi

echo "== stress"
P="--passes $(cfg passes 1)"
"$HARNESS" stress --seconds 20 $P | tee "$OUT/stress.txt"
"$HARNESS" stress --seconds 5 --block 1 $P | tee -a "$OUT/stress.txt"
"$HARNESS" stress --seconds 5 --sr 96000 --block 1024 $P | tee -a "$OUT/stress.txt"

echo "== bus layouts (Logic's mono and Mono->Stereo tracks)"
"$HARNESS" layouts --phrase "$(cfg phrase demo)" $P | tee "$OUT/layouts.txt"

echo "== UI snapshot"
if command -v xvfb-run > /dev/null; then
    xvfb-run -a -s "-screen 0 2560x1600x24" "$HARNESS" snapshot --out "$OUT/ui.png" --phrase "$(cfg phrase demo)" --passes "$(cfg passes 1)"
else
    "$HARNESS" snapshot --out "$OUT/ui.png" --phrase "$(cfg phrase demo)" --passes "$(cfg passes 1)" || echo "(snapshot skipped: no display)"
fi

echo "== automation (right-click menus and host gestures on every control)"
if command -v xvfb-run > /dev/null; then
    # The editor as shown, plus any other view its state can switch to (qa.json "automationState", e.g. allKnobs=1).
    xvfb-run -a -s "-screen 0 2560x1600x24" "$HARNESS" automation | tee "$OUT/automation.txt"
    if [[ -n "$(cfg automationState "")" ]]; then
        xvfb-run -a -s "-screen 0 2560x1600x24" "$HARNESS" automation --state "$(cfg automationState "")" | tee -a "$OUT/automation.txt"
    fi
else
    echo "(automation check skipped: needs xvfb-run)"
fi

if [[ -n "${PLUGINVAL:-}" && -d "$VST3" ]]; then
    echo "== pluginval"
    if command -v xvfb-run > /dev/null; then RUN=(xvfb-run -a -s "-screen 0 1920x1200x24"); else RUN=(); fi
    # pluginval's own Linux VST3 host sometimes crashes while it deletes the plugin after the last test, before
    # or after printing SUCCESS (a run-loop fd callback fires after its handler map is gone:
    # RunLoop::Impl::registerEventHandler; backtrace in the juce-gotchas skill). A failed test is a real failure.
    # A crash (killed by a signal) with no failed test runs again with the same random seed: pluginval's tests
    # are deterministic for a seed, so a crash of the plugin itself comes back and fails; the host's race doesn't.
    # A single clean run is required.
    seed=()
    for attempt in 1 2 3 4; do
        rc=0
        "${RUN[@]}" "$PLUGINVAL" --strictness-level 8 --validate-in-process --timeout-ms 600000 "${seed[@]}" --validate "$VST3" > "$OUT/pluginval.log" 2>&1 || rc=$?
        [[ $rc == 0 ]] && break
        if grep -q "^!!! Test" "$OUT/pluginval.log" || { [[ $rc -lt 128 ]] && ! grep -qx "SUCCESS" "$OUT/pluginval.log"; } || [[ $attempt == 4 ]]; then
            tail -40 "$OUT/pluginval.log"; echo "pluginval FAILED (exit $rc)"; exit 1
        fi
        seed=(--random-seed "$(grep -m1 -o 'Random seed: 0x[0-9a-fA-F]*' "$OUT/pluginval.log" | awk '{print $3}')")
        echo "pluginval's host crashed with no failed test (attempt $attempt, exit $rc); running again with ${seed[*]}"
    done
    tail -1 "$OUT/pluginval.log"
fi

echo "QA passed: $OUT"
