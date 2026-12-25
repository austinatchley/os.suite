#!/usr/bin/env bash
# Keeps a release draft up to date for each plugin version that isn't published yet. Used by release.yml.
#   release.sh needed <plugin>              prints true if the plugin needs a new draft for the current commit
#   release.sh draft <plugin> <file>...     makes the draft, or puts the new files in the one there is
# Needs GITHUB_REPOSITORY, and a GH_TOKEN that can write: others can't see drafts.
set -euo pipefail

command=$1 plugin=$2
shift 2
version=$(sed -nE 's/^project\(.* VERSION ([0-9.]+)\)/\1/p' "$plugin/plugin/CMakeLists.txt")
[ -n "$version" ]
tag=$plugin-v$version
commit=$(git rev-parse HEAD)
found=$(gh api --paginate "repos/$GITHUB_REPOSITORY/releases" \
  --jq ".[] | select(.tag_name == \"$tag\") | if .draft then .target_commitish else \"published\" end")

unchanged_since() {
  local parts=("$plugin" shared INSTALL.txt LICENSE THIRD_PARTY.md THIRD_PARTY_NOTICES.txt
    ".github/workflows/$plugin.yml" .github/workflows/release.yml ":!$plugin/README.md" ":!$plugin/docs")
  [ "$plugin" != particle-bus ] || parts+=(limiter/cpp)
  git cat-file -e "$1^{commit}" 2>/dev/null && git diff --quiet "$1" HEAD -- "${parts[@]}"
}

case $command in
needed)
  if [[ $found == *published* ]]; then
    echo "$tag is published. Raise the version to start the next one." >&2
    echo false
  elif [[ $found =~ ^[0-9a-f]{40}$ ]] && unchanged_since "$found"; then
    echo "The draft of $tag is up to date." >&2
    echo false
  else
    echo true
  fi
  ;;
draft)
  if [[ $found == *published* ]]; then  # while this was building
    echo "$tag is published. Its files stay as they are." >&2
    exit
  fi
  # GitHub makes the tag when the draft is published. One that is already there would keep its old commit.
  if [ -n "$(git ls-remote origin "refs/tags/$tag")" ]; then
    gh api --method DELETE "repos/$GITHUB_REPOSITORY/git/refs/tags/$tag"
  fi
  if [ -n "$found" ]; then
    gh release upload "$tag" "$@" --clobber
    gh release edit "$tag" --target "$commit"  # last: if anything fails before, the next run does all of it again
  else
    gh release create "$tag" "$@" --draft --prerelease --target "$commit" --title "os.$plugin $version" \
      --notes-file shared/release-notes.md
  fi
  ;;
esac
