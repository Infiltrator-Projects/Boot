#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Print candidates for qualified-releases.tsv without installing or executing them.
set -euo pipefail
export LC_ALL=C
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
manifest="$(dirname "$0")/qualified-releases.tsv"
changed=0
mismatches=0
if [[ $# == 1 && $1 == changed ]]; then
    changed=1
    awk -F '\t' 'NF!=7||seen[$1]++||ids[$2]++{exit 1}END{if(NR!=48)exit 1}' "$manifest"
    mapfile -t repos < <(cut -f1 "$manifest")
    set -- "${repos[@]}"
fi
(( $# > 0 ))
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
    if (( changed )); then
        read -r pinned id version expected name revision module < <(awk -v r="$repo" '$1==r' "$manifest")
        if [[ $version == "$tag" ]]; then
            [[ $pinned == "$repo" && $name == "$asset" && sha256:$expected == "$declared" ]]
            # A build on another runner can produce a different ELF.
            # Recompute the hash from the published archive even for pinned tags.
        fi
    fi
    file=$dir/package.deb
    curl --retry 4 --max-time 120 -fsSL --proto '=https' --proto-redir '=https' \
        "https://github.com/$project/releases/download/$tag/$asset" -o "$file"
    digest=$(sha256sum "$file" | cut -d' ' -f1)
    [[ sha256:$digest == "$declared" ]]
    source=$(gh api "repos/$project/commits/$tag" --jq .sha)
    [[ $source =~ ^[0-9a-f]{40}$ ]]
    [[ $(dpkg-deb -f "$file" Version) == "${tag#v}" ]]
    [[ $(dpkg-deb -f "$file" Architecture) == amd64 ]]
    recorded=$(dpkg-deb -f "$file" X-Infiltrator-Source-Revision)
    [[ -z $recorded || $recorded == "$source" ]]
    dpkg-deb -x "$file" "$dir/root"
    mapfile -t modules < <(find "$dir/root/System/Filesystems" -maxdepth 1 -type f -name '*.so')
    [[ ${#modules[@]} == 1 && ! -L ${modules[0]} ]]
    binary=$(sha256sum "${modules[0]}" | cut -d' ' -f1)
    recorded=$(dpkg-deb -f "$file" X-Infiltrator-Resource-SHA256)
    [[ -z $recorded || $recorded == "$binary" ]]
    id=$(basename "${modules[0]}" .so | tr '[:upper:]' '[:lower:]')
    [[ $id =~ ^[a-z0-9]+$ ]]
    if (( changed )); then
        expected_id=$(awk -v r="$repo" '$1==r{print $2}' "$manifest")
        [[ $id == "$expected_id" ]]
        if [[ $version == "$tag" ]]; then
            if [[ $revision == "$source" && $module == "$binary" ]]; then
                echo "VERIFIED $repo $tag $binary"
                continue
            fi
            echo "::error::Published source or module differs from manifest for $repo $tag"
            mismatches=$((mismatches+1))
        fi
    fi
    printf 'CANDIDATE\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$repo" "$id" "$tag" "$digest" "$asset" "$source" "$binary"
done
exit "$((mismatches != 0))"
