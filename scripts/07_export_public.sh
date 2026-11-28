#!/usr/bin/env bash
# scripts/07_export_public.sh — the tracked files of this repository at HEAD into a
# separate public git repository (make export), one commit per export. The home
# repository keeps its own history (with doom1.wad in its past and the author's
# machine in its commits); the public one starts clean and only ever gets the
# exported trees.
#
#   PUBLIC_REPO=<dir>     where (default build/public-repo; made on the first run)
#   PUBLIC_AUTHOR="Name <mail>"   the author of the public commits; otherwise
#                         user.name/user.email set in the public repository
#   MSG="..."             the commit message (default: the home commit's subject)
#
# Nothing is pushed: add a remote to the public repository and push it yourself.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
REPO="${PUBLIC_REPO:-${ROOT_DIR}/build/public-repo}"
HOME_REV=$(git -C "${ROOT_DIR}" rev-parse --short HEAD)
MSG="${MSG:-$(git -C "${ROOT_DIR}" log -1 --format=%s HEAD)}"

if [ -n "$(git -C "${ROOT_DIR}" status --porcelain --untracked-files=no)" ]; then
    echo "Warning: uncommitted changes; exporting HEAD (${HOME_REV}) without them"
fi

if [ ! -d "${REPO}/.git" ]; then
    mkdir -p "${REPO}"
    git -C "${REPO}" init -q -b main
    echo "New public repository: ${REPO}"
fi
if [ -n "${PUBLIC_AUTHOR:-}" ]; then
    AUTHOR_NAME="${PUBLIC_AUTHOR% <*}"
    AUTHOR_MAIL="${PUBLIC_AUTHOR##*<}"; AUTHOR_MAIL="${AUTHOR_MAIL%>}"
else
    AUTHOR_NAME=$(git -C "${REPO}" config --local user.name || true)
    AUTHOR_MAIL=$(git -C "${REPO}" config --local user.email || true)
fi
if [ -z "${AUTHOR_NAME}" ] || [ -z "${AUTHOR_MAIL}" ]; then
    echo "Error: who is the author of the public commits? Either"
    echo "  PUBLIC_AUTHOR=\"Name <mail>\" make export"
    echo "or once:"
    echo "  git -C ${REPO} config user.name \"Name\""
    echo "  git -C ${REPO} config user.email \"mail\""
    exit 1
fi

# the exported tree replaces everything but .git
find "${REPO}" -mindepth 1 -maxdepth 1 ! -name .git -exec rm -rf {} +
git -C "${ROOT_DIR}" archive --format=tar HEAD | tar -x -C "${REPO}"
rm -f "${REPO}/CLAUDE.md"

# what must never be published
bad=$(cd "${REPO}" && find . -path ./.git -prune -o -type f \( -iname '*.wad' -o -iname '*.nes' \
    -o -iname '*.zip' -o -iname 'master.dat' -o -iname 'critter.dat' -o -size +20M \) -print)
if [ -n "${bad}" ]; then
    echo "Error: not exported, these files must not be public:"
    echo "${bad}"
    exit 1
fi

git -C "${REPO}" add -A
if git -C "${REPO}" diff --cached --quiet; then
    echo "Nothing new since the last export"
    exit 0
fi
GIT_AUTHOR_NAME="${AUTHOR_NAME}" GIT_AUTHOR_EMAIL="${AUTHOR_MAIL}" \
GIT_COMMITTER_NAME="${AUTHOR_NAME}" GIT_COMMITTER_EMAIL="${AUTHOR_MAIL}" \
    git -C "${REPO}" commit -q -m "${MSG}" \
        -m "Exported from the home repository at ${HOME_REV}." \
        -m "Co-Authored-By: Claude <noreply@anthropic.com>"
git -C "${REPO}" log -1 --stat --format='%h %an: %s' | tail -5
echo "Public repository: ${REPO} (nothing pushed)"
