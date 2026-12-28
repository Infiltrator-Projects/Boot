#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Print candidates for qualified-releases.tsv without installing or executing them.
set -euo pipefail
export LC_ALL=C
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for repo in "$@"; do
    [[ $repo =~ ^Filesystem-[A-Za-z0-9-]+$ ]]
    project=Infiltrator-Projects/$repo
    dir=$work/$repo
    mkdir "$dir"
    gh api "repos/$project/releases/latest" > "$dir/release"
    tag=$(jq -er '.tag_name' "$dir/release")
    [[ $tag =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]
    jq -e '[.assets[] | select(.name|endswith(".deb"))] | length==1' "$dir/release" >/dev/null
    read -r asset declared < <(jq -r '.assets[] | select(.name|endswith(".deb")) | [.name,.digest] | @tsv' "$dir/release")
    [[ $asset =~ ^[A-Za-z0-9.+_~-]+\.deb$ && $declared =~ ^sha256:[0-9a-f]{64}$ ]]
    file=$dir/package.deb
    curl --retry 4 --max-time 120 -fsSL --proto '=https' --proto-redir '=https' \
        "https://github.com/$project/releases/download/$tag/$asset" -o "$file"
    digest=$(sha256sum "$file" | cut -d' ' -f1)
    [[ sha256:$digest == "$declared" ]]
    source=$(gh api "repos/$project/commits/$tag" --jq .sha)
    [[ $source =~ ^[0-9a-f]{40}$ ]]
    recorded=$(dpkg-deb -f "$file" X-Infiltrator-Source-Revision)
    [[ -z $recorded || $recorded == "$source" ]]
    dpkg-deb -x "$file" "$dir/root"
    mapfile -t modules < <(find "$dir/root/System/Filesystems" -maxdepth 1 -type f -name '*.so')
    test "${#modules[@]}" -eq 1
    binary=$(sha256sum "${modules[0]}" | cut -d' ' -f1)
    recorded=$(dpkg-deb -f "$file" X-Infiltrator-Resource-SHA256)
    [[ -z $recorded || $recorded == "$binary" ]]
    id=$(basename "${modules[0]}" .so | tr '[:upper:]' '[:lower:]')
    [[ $id =~ ^[a-z0-9]+$ ]]
    printf 'CANDIDATE\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$repo" "$id" "$tag" "$digest" "$asset" "$source" "$binary"
done
