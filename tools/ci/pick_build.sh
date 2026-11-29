#!/usr/bin/env bash
# What a CI job builds and releases (the macOS, Windows and release jobs all use this, so they agree).
# Appends to $GITHUB_ENV:
#   PLUGINS    targets to build (space-separated; empty = nothing)
#   RELEASES   targets to release as <Plugin>-v<version>
#   DD_ONLY    comma-separated targets when not every plugin is built (the packaging scripts read it)
# Releases come from a pushed <Plugin>-v<version> tag, a manual run with release = <Plugin>, or a push to
# main containing a plugin with "publish": true whose VERSION has no release yet.
# Needs GH_TOKEN, BEFORE (github.event.before) and RELEASE_INPUT (github.event.inputs.release).
set -eo pipefail
cd "$(dirname "$0")/../.."
meta() { python3 tools/ci/plugin_meta.py --only "$1" | python3 -c "import json,sys; p=json.load(sys.stdin)[0]; print($2)"; }
released() { gh release view "$1" --repo "$GITHUB_REPOSITORY" > /dev/null 2>&1; }
releases=""; only=""; nothing=""
if [[ "$GITHUB_REF" == refs/tags/*-v* ]]; then
    plugin="${GITHUB_REF_NAME%-v*}"; version="${GITHUB_REF_NAME##*-v}"
    python3 tools/ci/plugin_meta.py --only "$plugin" > /dev/null || { echo "::error::No plugin named '$plugin' in plugins/"; exit 1; }
    declared=$(meta "$plugin" "p['version']")
    [[ "$declared" == "$version" ]] || { echo "::error::Tag says $plugin $version but its CMakeLists.txt says VERSION $declared"; exit 1; }
    releases="$plugin"; only="$plugin"
elif [[ -n "$RELEASE_INPUT" ]]; then
    python3 tools/ci/plugin_meta.py --only "$RELEASE_INPUT" > /dev/null || { echo "::error::No plugin named '$RELEASE_INPUT' in plugins/"; exit 1; }
    version=$(meta "$RELEASE_INPUT" "p['version']")
    ! released "$RELEASE_INPUT-v$version" || { echo "::error::$RELEASE_INPUT $version is already released. Bump VERSION first."; exit 1; }
    releases="$RELEASE_INPUT"; only="$RELEASE_INPUT"
elif [[ "$GITHUB_EVENT_NAME" == push && "$GITHUB_REF" == refs/heads/main ]]; then
    # Release on version bump: every plugin with "publish": true in site.json whose VERSION has no release yet.
    for p in $(python3 tools/ci/plugin_meta.py --names); do
        if [[ "$(meta "$p" "p['site'].get('publish', False)")" == True ]] && ! released "$p-v$(meta "$p" "p['version']")"; then
            releases="$releases $p"
        fi
    done
fi
if [[ "$GITHUB_EVENT_NAME" == push && "$GITHUB_REF" != refs/tags/* ]]; then
    # Branch pushes build only what changed (plus releases due on main).
    picked="$(BEFORE="$BEFORE" tools/ci/pick_plugins.sh)"
    if [[ "$(echo $picked)" != "$(python3 tools/ci/plugin_meta.py --names | tr '\n' ' ' | xargs)" ]]; then
        only="$(echo $picked | tr ' ' ',')"
        [[ -n "$only" ]] || nothing=1
    fi
fi
if [[ -n "$only" ]]; then echo "DD_ONLY=$only" >> "$GITHUB_ENV"; fi
echo "RELEASES=$(echo $releases)" >> "$GITHUB_ENV"
if [[ -n "$nothing" ]]; then
    echo "PLUGINS=" >> "$GITHUB_ENV"
    echo "Building: nothing"
else
    names="$(python3 tools/ci/plugin_meta.py ${only:+--only $only} --names | tr -d '\r' | tr '\n' ' ')"
    echo "PLUGINS=$names" >> "$GITHUB_ENV"
    echo "Building: $names  Releasing: $(echo ${releases:-nothing})"
fi
