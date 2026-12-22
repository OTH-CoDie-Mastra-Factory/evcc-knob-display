#!/bin/sh
# Writes a release's update manifest for one board (issue #8) to stdout:
#   tools/mkmanifest.sh <version> <env> <firmware-<env>.bin> <owner/repo>
# The device fetches it from releases/latest/download/manifest-<env>.json.
set -eu
version=$1 env=$2 bin=$3 repo=$4
case "$version" in
  [0-9]*.[0-9]*.[0-9]*) ;;
  *) echo "mkmanifest: '$version' is not a version like 1.3.0" >&2; exit 1 ;;
esac
size=$(wc -c < "$bin" | tr -d ' ')
if command -v sha256sum >/dev/null; then sha=$(sha256sum "$bin" | cut -d' ' -f1)
else sha=$(shasum -a 256 "$bin" | cut -d' ' -f1); fi
printf '{"version": "%s", "url": "https://github.com/%s/releases/download/v%s/firmware-%s.bin", "sha256": "%s", "size": %s}\n' \
  "$version" "$repo" "$version" "$env" "$sha" "$size"
