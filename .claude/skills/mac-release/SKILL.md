---
name: mac-release
description: Build, sign, validate, package and release plugins for macOS and Windows (FL Studio, Logic, Ableton) through GitHub Actions, and explain installation to the user. Use when shipping a plugin, debugging the macOS or Windows CI job, or answering "how do I install it".
---

# macOS and Windows build and release

There is no Mac in the dev container. `.github/workflows/build.yml` does it on `macos-15` for every
plugin listed by `tools/ci/plugin_meta.py` (parsed from each `dd_add_plugin()` call):

1. Configure with `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 -DDD_BUILD_HARNESS=OFF`.
2. Build `<Name>_VST3` and `<Name>_AU`.
3. `tools/ci/package_macos.sh build dist`: `codesign` with the owner's Developer ID when
   `tools/ci/macos_signing.sh` found the certificates (see "Notarization" below), else ad-hoc `-s -` (required on Apple Silicon),
   `lipo -info` (must list both archs), `<Name>-<ver>-macOS.zip` (bundles + Install.command + README.txt,
   made with `ditto` so permissions survive) and `<Name>-<ver>-macOS.pkg` (pkgbuild per format with
   `BundleIsRelocatable=false`, then productbuild).
4. `auval -v aumu|aufx <code> Ddeo` after copying the component to `~/Library/Audio/Plug-Ins/Components`
   and killing `AudioComponentRegistrar`.
5. pluginval strictness 8 on the VST3 and on the AU (the installed .component: Logic Pro loads only AUs, and the
   AU wrapper's state, programs and editor view are not the VST3's code path). A bundle is validated again (up to three attempts) only when a run died in
   the runner VM's virtual GPU driver (`Assertion failed ... AppleParavirtCommandBuffer endCurrentChunk`
   during an editor test: the VM's paravirtual Metal driver, which real Macs never load); any other failure
   fails the job. Every push that touches shared code rebuilds Mirage, which hits it on most runs, so a
   Mirage crash can hold up another plugin's release.
6. Released plugins only, when Developer ID is set up: `tools/ci/notarize_macos.sh` (notarytool submit --wait,
   staple the pkg, staple the bundles inside the zip); the job's `notarized` output becomes `DD_NOTARIZED=1`
   for the release notes.
7. Upload artifact `macOS-installers`.

What each job builds and releases comes from `tools/ci/pick_build.sh` (macOS, Windows and release jobs alike).

## Windows (the `windows` job, `windows-2022`, Git Bash steps)

1. `git config --global core.autocrlf false` before checkout (scripts keep LF; `.gitattributes` keeps
   `Install.cmd` CRLF). The CI scripts call `python3`: a shim on PATH runs `python` and strips the CRLF its
   print() writes, or every name bash reads would end in `\r`.
2. vcvars64 (via vswhere) exported to `$GITHUB_ENV`, then configure with Ninja and
   `-DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_LINKER=lld-link -DCMAKE_AR=llvm-lib`
   (LLVM from the runner image; lld-link and llvm-lib because JUCE's LTO flag for clang-cl is `-flto`, which
   link.exe / lib.exe can't read). Never MSVC's cl.exe: Orbit uses Clang vector extensions, and the root
   CMakeLists.txt refuses it. The C++ runtime is linked statically (`CMAKE_MSVC_RUNTIME_LIBRARY`), so no
   Visual C++ Redistributable is needed. Harness and tests are off; only `<Name>_VST3` is built.
3. pluginval strictness 8 (`pluginval_Windows.zip`, logs uploaded on failure). Sample-based plugins get
   `<NAME>_LIBRARY` pointed at the restored libraries (Windows paths via `cygpath -w`).
4. `tools/ci/package_windows.sh`: `<Name>-<ver>-Windows.zip` (the .vst3 folder, "<Name> Library", Install.cmd +
   Install.ps1, README.txt in CRLF) and `<Name>-<ver>-Windows.exe` from `packaging/windows/installer.iss`
   (Inno Setup 6.3+, `choco upgrade innosetup`): VST3 -> `C:\Program Files\Common Files\VST3\<Name>.vst3`, library
   -> `C:\ProgramData\ddeonmadeit\<Name>\Library` (where the plug-in looks off macOS), AppId `ddeonmadeit.<Name>`
   (Settings > Apps entry `ddeonmadeit.<Name>_is1`, version in DisplayVersion), old files removed first,
   uninstaller in `C:\ProgramData\ddeonmadeit\Uninstall\<Name>`. Git Bash rewrites `/D...` switches as paths,
   so ISCC runs under `MSYS_NO_PATHCONV=1`.
5. `tools/ci/test_install_ps1.ps1` runs the site's `install.ps1` (a copy whose URLs are `file:///` the
   installers just built) in Windows PowerShell 5.1: install everything, "already installed", `-Reinstall`, an
   unknown name, then the uninstaller.
6. Upload artifact `Windows-installers`.

Not code-signed: SmartScreen may say "Windows protected your PC" on a double-clicked .exe (More info > Run
anyway). The PowerShell command avoids it (files fetched by PowerShell carry no download mark). Signing needs
the owner's Authenticode certificate (or Azure Trusted Signing), then a `signtool sign` of the DLL and the
installer in `package_windows.sh` (not written yet).

## Release and site

The `release` job (push to main, a release tag, or a manual run with release = <Name>) runs after Linux QA,
macOS and Windows all passed: for each plugin `pick_build.sh` lists, `gh release create <Name>-v<version>` (the
tag is created at the built commit) named "<Name> <version>" with the four installers
(`-macOS.pkg/.zip`, `-Windows.exe/.zip`) and notes from `tools/site/release_notes.py` (Windows and Mac steps).

The Linux job runs the full audio QA (`tools/qa/run_qa.sh`) plus pluginval, uploads `qa-report`, and
renders preset previews (`tools/site/make_previews.py`) as the `site-previews` artifact.

The `site` job (push to main or a release tag, after the release job) queries the releases API, runs
`tools/site/build_site.py` (writes `index.html`, `install.sh`, the Terminal installer, and `install.ps1`, the
PowerShell one) and force-pushes a single-commit `gh-pages` branch. The page shows the visitor's system (a
Windows / Mac switch, remembered per browser). GitHub Pages serves it at
**https://ddeonmadeit.github.io/plugins-/** (Pages was enabled automatically by the first gh-pages push;
nothing to configure). Each plugin's card uses `plugins/<Name>/site.json` and its newest release.

## Checking CI from the container

Use `gh api` (REST; GraphQL porcelain such as `gh run list` is refused here) on `ddeonmadeit/plugins-`:
`actions/runs?branch=<b>&per_page=1` finds the run, `actions/runs/<id>/jobs` its jobs and step states,
`actions/jobs/<id>/logs` a finished job's log (CRLF on Windows: `tr -d '\r'` before grepping), and
`check-runs/<job id>/annotations` why a job was cancelled. Logs exist only once a job has ended. Wait with a
background until-loop, not a foreground sleep. Re-runs, dispatches and the cache list answer 403 from this
container. After a push, find the run for the branch, wait for it, read failing job logs. Fix and push
again until every job is green.

## Releasing

1. Fill in `plugins/<Name>/site.json` and set `"publish": true` (first release only).
2. Set `VERSION` in `plugins/<Name>/CMakeLists.txt` to a version that has no release yet (semver; bump it
   for every update). Commit and push to `main`. That's the release: the macOS job notices the unreleased
   version, builds and validates it, and creates the Release; the site job then updates the page.
   Nothing is released if any QA, auval or pluginval step fails.

Other triggers (same result): the owner can tap Actions > Build plugins > Run workflow with
release = <Name>, or push a `<Name>-v<version>` tag from their own machine. From this container neither
works: the GitHub integration gets 403 on workflow dispatch and the git proxy drops tag pushes. Plain
branch pushes are fine, hence the version-bump model.
3. When the run finishes, verify: `gh api repos/ddeonmadeit/plugins-/actions/runs/<id>` shows it green; the asset URL
   `https://github.com/ddeonmadeit/plugins-/releases/download/<Name>-v<ver>/<Name>-<ver>-macOS.pkg` (and
   `-Windows.exe`) answers `curl -sI` with 302; https://ddeonmadeit.github.io/plugins-/ shows the version.

If the macOS job is cancelled before any step ran (annotation "The job was not acquired by Runner of type
hosted even after multiple attempts": GitHub ran out of macOS runners), nothing is released, and from this
container a re-run or dispatch gets 403. The release is still due, so the next push to `main` releases it
(`pick_plugins.sh` adds every plugin whose VERSION has no release): push the next real commit, never an
empty one. A main run whose `libraries` cache was evicted (7 days unused, or the repo's 10 GB cache limit)
rebuilds it first (about an hour). A cache saved by a branch run is visible only to that branch, so after
testing on a branch with a cold cache, main rebuilds the libraries once more. The arm64 Mac pool runs short
now and then ("Due to capacity constraints ... macOS arm64 runners"); keep `macos-15` anyway: an Intel
runner would validate only the x86_64 slice, and most users are on Apple Silicon.

The repo is public, so release assets download without a GitHub login. Never delete a release tag that
users may have linked to; ship a new version instead. Releases made by CI do not trigger other workflows
(GITHUB_TOKEN events never do), which is why the site job lives in the same workflow.

## Notarization (no "Apple could not verify" warning on a double-clicked .pkg)

Gatekeeper shows that warning for any downloaded installer Apple hasn't notarized. Only the owner can
fix that for double-clicks: it needs their **Apple Developer Program** membership (paid, yearly). The
certificate carries the name on their Apple account (for an individual, their legal name); where we
pick an author name ourselves, the owner's is **DEON**. The CI half is built and waits for these
repository secrets (Settings > Secrets and variables > Actions):

| Secret | What |
| --- | --- |
| `MACOS_CERTS_P12` | base64 of one .p12 exported from Keychain Access holding both "Developer ID Application" and "Developer ID Installer" (with private keys): `base64 -i certs.p12 \| pbcopy` |
| `MACOS_CERTS_PASSWORD` | the password chosen when exporting the .p12 |
| `APPLE_ID` | the Apple Account email of the developer account |
| `APPLE_APP_PASSWORD` | an app-specific password from account.apple.com > Sign-In and Security |
| `APPLE_TEAM_ID` | optional; read from the certificate name otherwise |

Certificates: developer.apple.com > Certificates > + > Developer ID Application, then again for Developer
ID Installer (each needs a CSR from Keychain Access > Certificate Assistant > Request a Certificate From a
Certificate Authority, saved to disk); double-click the downloaded .cer files, then select both in
Keychain Access > My Certificates and Export as one .p12.

With the secrets in place every build is Developer ID signed (hardened runtime, timestamp, signed pkg)
and every release is notarized and stapled; a failed notarization fails the job, so nothing un-notarized
is released by accident. Releases made before that stay un-notarized: bump each plugin's VERSION to ship
notarized ones. `release_notes.py` adds `<!-- dd:notarized -->` to notarized releases and the page drops
the warning text and Terminal box for them.

Until then, the no-warning route is the Terminal installer on the site: files curl downloads get no
quarantine flag, so Gatekeeper never assesses them, and `installer` doesn't either.

## What to tell the user about installing

- No warning, everything at once: paste `curl -fsSL https://ddeonmadeit.github.io/plugins-/install.sh | bash`
  into Terminal (`| bash -s Sunburst` for one plugin, `-s -- --reinstall` to force). It skips plugins whose
  installed VST3 already has the newest version, checks each download's SHA-256 from the release, runs
  `sudo installer` on the same .pkg, and moves older user-folder copies (from Install.command) to the Trash.
  `tools/site/install.sh` is the template; it must stay macOS bash 3.2 compatible.
- Double-click the `.pkg`. While it is not notarized, macOS says "Apple could not verify ..." the first time:
  Done, then System Settings > Privacy & Security > "Open Anyway", then run it again. Installs to
  `/Library/Audio/Plug-Ins/VST3` and `/Library/Audio/Plug-Ins/Components`.
- No-admin route: unzip, then in Terminal `bash ~/Downloads/<folder>/Install.command`. It copies to
  `~/Library/Audio/Plug-Ins/...` and strips the quarantine flag (unsigned plug-ins with that flag are blocked).
- Sample-based plugins (Kitroom) also ship their sound library: the `.pkg` installs it to
  `/Library/Application Support/ddeonmadeit/<Name>/Library`, `Install.command` copies the zip's
  `<Name> Library` folder to `~/Library/Application Support/...`. CI builds it in the `libraries` job
  (cached; see `.claude/skills/sample-plugin/SKILL.md`), the macOS job restores it and passes it to
  `package_macos.sh build dist libraries`.
- FL Studio: Options > Manage plugins > Find more plugins / Start scan; instruments show under Generators.
  If missing, add the folders above to "Plugin search paths". FL's piano roll names MIDI 60 "C5", so a
  real-pitch 808 lives around FL "C2-C3".
- Ableton Live: Settings (Cmd+,) > Plug-Ins: "Use Audio Units" and "Use VST3 Plug-In System Folders" on, then
  Rescan (Option-click = full rescan, Live 12.1+ only scans by itself on first launch). Plug-ins appear in the
  browser under Plug-Ins. Ableton names MIDI 60 "C3" (two octaves below FL's names): the plugins follow the
  host via `dd::noteName()`. Live shows a plug-in's parameters in its device panel only up to 64; above that,
  touching a control in the plug-in window puts it in the automation chooser (or use Configure).
- Logic Pro (Mac only) loads only the AU and checks every new or updated one by itself when it starts (its own
  auval run), so: quit Logic, install, reopen. Instruments: Software Instrument track > Instrument slot > AU
  Instruments > ddeonmadeit; effects: Audio FX slot > Audio Units > ddeonmadeit, with Mono / Mono->Stereo /
  Stereo versions on a mono track (from the layouts the plugin accepts). A plug-in Logic once found broken
  stays off until Logic Pro > Settings > Plug-in Manager > select it > "Reset & Rescan Selection". Logic names
  MIDI 60 "C3" like Ableton (`dd::host()` detects it). Automation: press A, pick the parameter in the track's
  automation menu, or move the control in Latch / Touch mode (edits are gestures, so Logic records them).
  Logic bypasses plug-ins with latency above its limit while Low Latency Mode is on (Aircheck: 60 ms).
- Install text lives in tools/site/template.html, tools/site/release_notes.py, tools/site/install.sh / install.ps1,
  packaging/macos/{README.txt,Install.command}, packaging/windows/{README.txt,installer.iss,Install.ps1} and each
  plugin's site.json / README.txt: keep FL Studio and Ableton steps side by side, for Mac and Windows, and Logic's
  on the Mac (site.json `installTipsMac` holds Mac-only lines; the page and release notes add where to find it).
