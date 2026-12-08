#!/usr/bin/env bash
# Builds the macOS DMG of a published release and attaches it, for a release
# that was published without it because GitHub assigned no macOS arm64 runner.
#
# Usage: scripts/attach-macos-dmg.sh <tag> <run-id> [max-attempts]
#   <run-id>: a "Build Rclone Browser" run of the tagged commit (the tag's run,
#             or a branch run of the same commit) whose macOS job did not run.
#   max-attempts: how many times the macOS job is re-run (default 8; GitHub
#             cancels a job that gets no runner after about 15 minutes).
#
# Each attempt re-runs only the macOS job of that run (in the tag's run its
# dependent release_macos job also runs and attaches the DMG itself). When the
# job succeeds, the DMG artifact is uploaded to the release (--clobber: also
# fine when release_macos already did it), and the note "The macOS (Apple
# Silicon) DMG is not attached yet" is removed from the release notes.
# Needs gh logged in with write access to the repository.
set -euo pipefail

if [ $# -lt 2 ]; then
  sed -n '2,17p' "$0" >&2
  exit 64
fi
TAG=$1
RUN=$2
MAX=${3:-8}
REPO=${RB_REPO:-manprint/RcloneBrowser}

gh release view "$TAG" --repo "$REPO" >/dev/null

sha_tag=$(gh api "repos/$REPO/commits/$TAG" --jq .sha)
sha_run=$(gh run view "$RUN" --repo "$REPO" --json headSha --jq .headSha)
if [ "$sha_tag" != "$sha_run" ]; then
  echo "attach-macos-dmg: run $RUN built $sha_run, but $TAG is $sha_tag" >&2
  exit 2
fi

macos_job() {
  gh run view "$RUN" --repo "$REPO" --json jobs \
    --jq '.jobs[] | select(.name | test("macOS")) | "\(.databaseId) \(.status) \(.conclusion)"'
}

attempt=0
while :; do
  read -r job status conclusion < <(macos_job)
  if [ "$status" = completed ] && [ "$conclusion" = success ]; then
    break
  fi
  if [ "$status" != completed ]; then
    echo "$(date -Is) macOS job $job: $status, waiting"
    sleep 60
    continue
  fi
  attempt=$((attempt + 1))
  if [ "$attempt" -gt "$MAX" ]; then
    echo "attach-macos-dmg: no macOS runner after $MAX attempts" >&2
    exit 1
  fi
  echo "$(date -Is) attempt $attempt/$MAX: re-running macOS job $job ($conclusion)"
  # the run may still be finishing another re-run of it
  until gh run rerun "$RUN" --repo "$REPO" --job "$job" 2>/dev/null; do
    sleep 60
  done
  sleep 30
done

dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
gh run download "$RUN" --repo "$REPO" --name macos-arm64 --dir "$dir"
ls -l "$dir"
gh release upload "$TAG" "$dir"/*.dmg --clobber --repo "$REPO"

body=$(gh release view "$TAG" --repo "$REPO" --json body --jq .body)
if grep -q 'DMG is not attached yet' <<<"$body"; then
  grep -v 'DMG is not attached yet' <<<"$body" | sed '/./,$!d' > "$dir/notes.md"
  gh release edit "$TAG" --repo "$REPO" --notes-file "$dir/notes.md"
fi
echo "$(date -Is) $TAG: macOS DMG attached"
