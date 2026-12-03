# GITHUB_UPLOAD.md — Law Enforcement Sniffer 2.0.0 → GitHub, from Termux on Android

Target: `https://github.com/z3r001/Phantom-Flipper-Suite`, folder `law-enforcement-alerter/`, plus one line in the README index of
the repository and the workflow `.github/workflows/build-fap.yml`. You are already logged in with `gh` and `git`; step 1 checks it.

Nothing here was run from the authoring side (no access to your account or your phone): the commands are standard `git` / `gh`
and are written to stop at the first error (`set -e`). Read each block before you paste it.

**Privacy rule.** Use only the public identity of the GitHub account. Never put a private e-mail address in a commit, in a file or
in a message: step 2 takes the address from GitHub's own `noreply` form, so no personal address is needed.

## 1. Tools and login

```bash
pkg update -y && pkg install -y git gh unzip rsync python
termux-setup-storage              # once: lets Termux read ~/storage/downloads
gh auth status                    # must say: Logged in to github.com as z3r001
```

If it does not say that: `gh auth login` (GitHub.com → HTTPS → Login with a web browser), then `gh auth setup-git`.

## 2. Identity of the commits (public noreply address only)

```bash
gh auth setup-git
USER_ID="$(gh api user --jq .id)"
git config --global user.name  "z3r001"
git config --global user.email "${USER_ID}+z3r001@users.noreply.github.com"
git config --global --get user.email      # check: it ends with @users.noreply.github.com
```

## 3. Unpack the archive

Copy `LawEnforcementSniffer_2.0.0_proiect_complet.zip` to the Download folder of the phone, then:

```bash
set -e
mkdir -p ~/lesniffer && cd ~/lesniffer
rm -rf pkg && mkdir pkg
unzip -q ~/storage/downloads/LawEnforcementSniffer_2.0.0_proiect_complet.zip -d pkg
ls pkg                            # law_enforcement_sniffer/  tests/  tools/  dist/  README.md  CHANGELOG.yaml ...
```

## 4. Clone the repository and put the project in its folder

```bash
set -e
cd ~/lesniffer
[ -d Phantom-Flipper-Suite ] || gh repo clone z3r001/Phantom-Flipper-Suite
cd Phantom-Flipper-Suite
git checkout -B law-enforcement-sniffer-2.0.0
mkdir -p law-enforcement-alerter
rsync -a --delete ../pkg/ law-enforcement-alerter/ 2>/dev/null || { rm -rf law-enforcement-alerter && cp -r ../pkg law-enforcement-alerter; }
```

(`rsync` is optional; the fallback replaces the folder.) The workflow must live at the root of the repository, not in the sub-folder.
The project's workflow assumes the project root is the repository root, so it is copied with its paths adapted:

```bash
set -e
cd ~/lesniffer/Phantom-Flipper-Suite
mkdir -p .github/workflows
sed -e 's#"law_enforcement_sniffer/\*\*"#"law-enforcement-alerter/law_enforcement_sniffer/**"#' \
    -e 's#"tests/\*\*"#"law-enforcement-alerter/tests/**"#' \
    -e 's#"dist/\*\*"#"law-enforcement-alerter/dist/**"#' \
    -e 's#"\*\.md"#"law-enforcement-alerter/*.md"#' \
    -e 's#"CHANGELOG.yaml"#"law-enforcement-alerter/CHANGELOG.yaml"#' \
    -e 's#"\.github/workflows/build-fap.yml"#".github/workflows/law-enforcement-alerter.yml"#' \
    law-enforcement-alerter/.github/workflows/build-fap.yml > .github/workflows/law-enforcement-alerter.yml
rm -rf law-enforcement-alerter/.github
grep -n "defaults:" -A3 .github/workflows/law-enforcement-alerter.yml | head
```

Then make the jobs run inside the sub-folder: add, under the existing `defaults:` block of the file, a `working-directory`:

```bash
cd ~/lesniffer/Phantom-Flipper-Suite
python3 - <<'PY'
import re, pathlib
p = pathlib.Path(".github/workflows/law-enforcement-alerter.yml")
t = p.read_text()
t = t.replace("    shell: bash\n", "    shell: bash\n    working-directory: law-enforcement-alerter\n", 1)
p.write_text(t)
PY
```

Caution: the `build` job checks the app out into `app/` and works with `working-directory: app`; with a sub-folder layout that job
needs `app/law-enforcement-alerter` in its paths. Because this workflow has never run on GitHub, the simplest safe way is to start
it by hand (`workflow_dispatch`) after the push, read the first error, and fix that path in the YAML. If you prefer not to maintain it,
leave `.github/` out of the commit (skip the two blocks above): the project builds with the commands of `README.md` section 2.

## 5. Add the line to the README index

```bash
cd ~/lesniffer/Phantom-Flipper-Suite
grep -n "law-enforcement-alerter" README.md || printf '%s\n' \
  '- [law-enforcement-alerter](law-enforcement-alerter/) — Law Enforcement Sniffer 2.0.0: TETRA 380-385 MHz / PMR446 presence monitor (RSSI only) for Flipper Zero, Momentum API 87.1.' >> README.md
tail -3 README.md
```

If your README index is a table, edit that line by hand to match its columns.

## 6. Commit and push (a branch and a pull request, so you can read the diff first)

```bash
set -e
cd ~/lesniffer/Phantom-Flipper-Suite
git add -A
git status --short | head -20
git commit -m "Add Law Enforcement Sniffer 2.0.0 (law-enforcement-alerter)" \
           -m "TETRA 380-385 MHz / PMR446 RSSI monitor for Flipper Zero (Momentum API 87.1): per-band CC1101 VCO profile with PLL lock check and a narrow-band preset, GPS switch with auto-off, CSV session log, disclaimer at the head of Settings; no accelerometer, no splash, the siren rendered by a timer instead of a thread, short stage codes, dead code removed. Host-tested only (simulator, ASan/UBSan, TSan); not run on a radio bench." \
           -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>" \
           -m "Claude-Session: https://claude.ai/code/session_01KgGP7XFuvKvYAPZ8e1VbE5"
git push -u origin law-enforcement-sniffer-2.0.0
gh pr create --fill --base main \
  --body $'Law Enforcement Sniffer 2.0.0 in law-enforcement-alerter/.\n\nHost-tested only (simulator, sanitizers); nothing was measured on a radio bench. See KNOWN_ISSUES.md.\n\n🤖 Generated with [Claude Code](https://claude.com/claude-code)\n\nhttps://claude.ai/code/session_01KgGP7XFuvKvYAPZ8e1VbE5'
```

If the default branch is not `main`: `gh repo view --json defaultBranchRef --jq .defaultBranchRef.name` and use that name.
Merge from the phone with `gh pr merge --squash --delete-branch` after you have read the diff on GitHub.

## 7. Check the secret and the e-mail before anything goes public

```bash
cd ~/lesniffer/Phantom-Flipper-Suite
git log -1 --format='%an <%ae>'                         # the noreply address
git grep -n -i "gmail.com" -- law-enforcement-alerter | head
```

The only address that may appear is the public contact written in the documents. If the second command prints anything else, remove it
before you push.

## 8. Build the .fap on GitHub (optional)

```bash
gh workflow run "Build FAP" --ref law-enforcement-sniffer-2.0.0
gh run watch                                            # then: gh run download <id>  → law_enforcement_sniffer.fap
```

The `.fap` of this delivery was built in the sandbox with Momentum `d3f89df` (API 87.1); its SHA-256 is in `dist/SHA256SUMS`.
