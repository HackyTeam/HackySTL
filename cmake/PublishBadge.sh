#!/usr/bin/env bash
# Publishes one badge JSON file to the badges branch of this repository. The README
# badges read the files from raw.githubusercontent.com.
#
# Usage: PublishBadge.sh BADGE.json
#
# Run it from the checkout of the repository. actions/checkout has already set the
# credentials that git push needs. The branch is created on the first publish. Each
# attempt starts from the current branch, and a rejected push is retried, so runs that
# publish at the same time do not overwrite each other's files.
set -euo pipefail

if [ "$#" -ne 1 ]; then
    echo "usage: PublishBadge.sh BADGE.json" >&2
    exit 2
fi

badge="$1"
name="$(basename "$badge")"

publish_once() {
    local work result=0
    work="$(mktemp -d)/badges"

    git branch -D badges > /dev/null 2>&1 || true
    if git ls-remote --exit-code --heads origin badges > /dev/null 2>&1; then
        git fetch --quiet origin badges
        git worktree add --quiet -B badges "$work" origin/badges
    else
        git worktree add --quiet --orphan -b badges "$work"
    fi

    cp "$badge" "$work/$name"
    git -C "$work" add "$name"
    if git -C "$work" diff --cached --quiet; then
        echo "$name is already up to date on the badges branch"
    else
        git -C "$work" -c user.name="github-actions[bot]" \
            -c user.email="41898282+github-actions[bot]@users.noreply.github.com" \
            commit --quiet -m "Update $name badge" || result=$?
        if [ "$result" -eq 0 ]; then
            git -C "$work" push --quiet origin HEAD:refs/heads/badges || result=$?
        fi
    fi

    git worktree remove --force "$work"
    rm -rf "$(dirname "$work")"
    return "$result"
}

for attempt in 1 2 3; do
    if publish_once; then
        exit 0
    fi
    echo "Publishing $name failed on attempt $attempt" >&2
    sleep $((attempt * 5))
done
exit 1
