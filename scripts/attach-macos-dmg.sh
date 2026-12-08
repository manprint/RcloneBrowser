#!/usr/bin/env bash
# Builds the macOS DMG of a published release and attaches it, for a release
# that was published without it because GitHub assigned no macOS arm64 runner.
#
# Usage: scripts/attach-macos-dmg.sh <tag> <run-id>
#   <run-id>: a "Build Rclone Browser" run of the tagged commit (the tag's run,
#             or a branch run of the same commit) whose macOS job did not run.
#
# It re-runs only the macOS job of that run, again and again, until the job is
# green: GitHub cancels a job that gets no runner after about 15 minutes, and
# such a cancel is retried with no limit. Then it uploads the DMG to the
# release (--clobber: also fine when the release_macos job already did it),
# checks that the release lists it, and removes the note "The macOS (Apple
# Silicon) DMG is not attached yet" from the release notes. Errors of gh (the
# network, the API) are retried too.
#
# Only a macOS job that got a runner and failed (a build or test error, which
# a re-run does not fix) stops it after RB_MAX_FAILURES such failures in a row
# (default 3); RB_MAX_FAILURES=0 retries those forever as well.
# Needs gh logged in with write access to the repository.
set -uo pipefail

if [ $# -lt 2 ]; then
  sed -n '2,21p' "$0" >&2
  exit 64
fi
TAG=$1
RUN=$2
REPO=${RB_REPO:-manprint/RcloneBrowser}
MAX_FAILURES=${RB_MAX_FAILURES:-3}

log() { echo "$(date -Is) $*"; }

# runs a gh command until it succeeds; its output goes to stdout
retry() {
  local out
  until out=$("$@" 2>&1); do
    log "retrying in 60s after: $* -> $(tail -n1 <<<"$out")" >&2
    sleep 60
  done
  printf '%s' "$out"
}

retry gh release view "$TAG" --repo "$REPO" --json tagName >/dev/null
sha_tag=$(retry gh api "repos/$REPO/commits/$TAG" --jq .sha)
sha_run=$(retry gh run view "$RUN" --repo "$REPO" --json headSha --jq .headSha)
if [ "$sha_tag" != "$sha_run" ]; then
  echo "attach-macos-dmg: run $RUN built $sha_run, but $TAG is $sha_tag" >&2
  exit 2
fi

attempt=0
failures=0
while :; do
  read -r job status conclusion <<<"$(retry gh run view "$RUN" --repo "$REPO" \
    --json jobs --jq '.jobs[] | select(.name | test("macOS")) |
      "\(.databaseId) \(.status) \(.conclusion)"')"
  if [ "$status" = completed ] && [ "$conclusion" = success ]; then
    log "macOS job $job is green"
    break
  fi
  if [ "$status" != completed ]; then
    sleep 60
    continue
  fi
  if [ "$conclusion" = failure ]; then
    failures=$((failures + 1))
    log "macOS job $job ran and failed ($failures in a row)"
    if [ "$MAX_FAILURES" -gt 0 ] && [ "$failures" -ge "$MAX_FAILURES" ]; then
      echo "attach-macos-dmg: the macOS build fails, a re-run does not fix it;" \
        "see https://github.com/$REPO/actions/runs/$RUN" >&2
      exit 1
    fi
  else
    failures=0
  fi
  attempt=$((attempt + 1))
  log "attempt $attempt: re-running macOS job $job ($conclusion)"
  # also retried while the run is still finishing another re-run of it
  retry gh run rerun "$RUN" --repo "$REPO" --job "$job" >/dev/null
  sleep 30
done

dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
until gh release view "$TAG" --repo "$REPO" --json assets \
  --jq '.assets[].name' 2>/dev/null | grep -q '\.dmg$'; do
  rm -rf "${dir:?}"/*
  retry gh run download "$RUN" --repo "$REPO" --name macos-arm64 --dir "$dir" >/dev/null
  ls -l "$dir"
  retry gh release upload "$TAG" "$dir"/*.dmg --clobber --repo "$REPO" >/dev/null
done
log "$TAG lists $(gh release view "$TAG" --repo "$REPO" --json assets \
  --jq '[.assets[].name | select(endswith(".dmg"))] | join(" ")')"

body=$(retry gh release view "$TAG" --repo "$REPO" --json body --jq .body)
if grep -q 'DMG is not attached yet' <<<"$body"; then
  grep -v 'DMG is not attached yet' <<<"$body" | sed '/./,$!d' > "$dir/notes.md"
  retry gh release edit "$TAG" --repo "$REPO" --notes-file "$dir/notes.md" >/dev/null
fi
log "$TAG: macOS DMG attached"
