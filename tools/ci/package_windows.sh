#!/usr/bin/env bash
# Package every built plugin for Windows (64-bit VST3). Runs in Git Bash on the Windows runner.
#   tools/ci/package_windows.sh [build-dir] [dist-dir] [libraries-dir]
# Produces, per plugin:
#   dist/<Plugin>-<version>-Windows.exe   installer (Inno Setup 6.3+, packaging/windows/installer.iss)
#                                         -> C:\Program Files\Common Files\VST3\<Plugin>.vst3
#                                         (+ C:\ProgramData\ddeonmadeit\<Plugin>\Library for sample libraries)
#   dist/<Plugin>-<version>-Windows.zip   <Plugin>.vst3 (+ "<Plugin> Library") + Install.cmd / Install.ps1 + README.txt
# README.txt is packaging/windows/README.txt followed by plugins/<Plugin>/README.txt when it exists.
# Not code-signed yet: that needs the owner's Windows code-signing certificate.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="${1:-$ROOT/build}"
DIST="${2:-$ROOT/dist}"
LIBS="${3:-$ROOT/libraries}"
mkdir -p "$DIST"
DIST="$(cd "$DIST" && pwd)"

ISCC="${ISCC:-}"
for c in "/c/Program Files (x86)/Inno Setup "*/ISCC.exe "/c/Program Files/Inno Setup "*/ISCC.exe; do
    [[ -n "$ISCC" || ! -f "$c" ]] || ISCC="$c"
done
[[ -n "$ISCC" ]] || { echo "Inno Setup's ISCC.exe not found (choco install innosetup)"; exit 1; }
command -v 7z > /dev/null || PATH="/c/Program Files/7-Zip:$PATH"

# DD_ONLY=SubGrit restricts packaging to the plugins built in this run.
python3 "$ROOT/tools/ci/plugin_meta.py" ${DD_ONLY:+--only "$DD_ONLY"} > "$DIST/plugins.json"
# Paths go to Windows Python as separate arguments: Git Bash converts those (/d/a/... -> D:/a/...), not paths
# inside a -c string.
count=$(python3 -c "import json, sys; print(len(json.load(open(sys.argv[1]))))" "$DIST/plugins.json")

for i in $(seq 0 $((count - 1))); do
    meta() { python3 -c "import json, sys; print(json.load(open(sys.argv[1]))[$i]['$1'])" "$DIST/plugins.json"; }
    target=$(meta target); product=$(meta product); version=$(meta version); kind=$(meta kind)
    vst3="$BUILD/plugins/$target/${target}_artefacts/Release/VST3/$product.vst3"
    [[ -f "$vst3/Contents/x86_64-win/$product.vst3" ]] || { echo "missing $vst3/Contents/x86_64-win/$product.vst3"; exit 1; }
    echo "== $target $version"

    stage="$DIST/stage/$target-$version-Windows"
    rm -rf "$stage"; mkdir -p "$stage"
    cp -r "$vst3" "$stage/$product.vst3"
    haslib=0
    if [[ -f "$ROOT/plugins/$target/library/build_library.py" ]]; then
        [[ -f "$LIBS/$target/catalog.json" ]] || { echo "missing sample library $LIBS/$target"; exit 1; }
        cp -r "$LIBS/$target" "$stage/$product Library"
        haslib=1
    fi
    cp "$ROOT/packaging/windows/Install.cmd" "$ROOT/packaging/windows/Install.ps1" "$stage/"
    {
        cat "$ROOT/packaging/windows/README.txt"
        if [[ -f "$ROOT/plugins/$target/README.txt" ]]; then echo; cat "$ROOT/plugins/$target/README.txt"; fi
    } | sed 's/\r$//; s/$/\r/' > "$stage/README.txt"   # CRLF, for Notepad

    # zip: the staged folder as its single top-level folder (FLAC doesn't compress further: fast setting)
    (cd "$DIST/stage" && 7z a -tzip -mx=1 "$(cygpath -w "$DIST/$target-$version-Windows.zip")" "$target-$version-Windows" > /dev/null)

    # installer (MSYS_NO_PATHCONV: Git Bash would otherwise rewrite ISCC's /D switches as paths)
    MSYS_NO_PATHCONV=1 "$ISCC" /Qp "/DProduct=$product" "/DVersion=$version" "/DKind=$kind" "/DHasLibrary=$haslib" \
        "/DStage=$(cygpath -w "$stage")" "/DOutDir=$(cygpath -w "$DIST")" "/DOutName=$target-$version-Windows" \
        "$(cygpath -w "$ROOT/packaging/windows/installer.iss")"
done

rm -rf "$DIST/stage"
ls -la "$DIST"
