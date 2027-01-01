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
    mapfile -t modules < <(find "$dir/root/System/Libraries/Filesystems" -maxdepth 1 -type f -name '*.so')
    [[ ${#modules[@]} == 1 && ! -L ${modules[0]} ]]
    binary=$(sha256sum "${modules[0]}" | cut -d' ' -f1)
    recorded=$(dpkg-deb -f "$file" X-Infiltrator-Resource-SHA256)
    [[ -z $recorded || $recorded == "$binary" ]]
    # The provider ID is independent of the spelling and case of its filename.
    case "$repo" in
        Filesystem-ADFS) id=adfs; expected='ADFS.so' ;;
        Filesystem-APFS) id=apfs; expected='APFS.so' ;;
        Filesystem-BFS) id=bfs; expected='BFS.so' ;;
        Filesystem-Bcachefs) id=bcachefs; expected='bcachefs.so' ;;
        Filesystem-BeFS) id=befs; expected='BeFS.so' ;;
        Filesystem-Btrfs) id=btrfs; expected='Btrfs.so' ;;
        Filesystem-CPM) id=cpm; expected='CPM.so' ;;
        Filesystem-EFS) id=efs; expected='EFS.so' ;;
        Filesystem-EXT2) id=ext2; expected='ext2.so' ;;
        Filesystem-EXT3) id=ext3; expected='ext3.so' ;;
        Filesystem-EXT4) id=ext4; expected='ext4.so' ;;
        Filesystem-F2FS) id=f2fs; expected='F2FS.so' ;;
        Filesystem-FAT12) id=fat12; expected='FAT12.so' ;;
        Filesystem-FAT16) id=fat16; expected='FAT16.so' ;;
        Filesystem-FAT32) id=fat32; expected='FAT32.so' ;;
        Filesystem-FFS) id=ffs; expected='FFS.so' ;;
        Filesystem-FOS) id=fosfat; expected='Fosfat.so' ;;
        Filesystem-GFS2) id=gfs2; expected='GFS2.so' ;;
        Filesystem-HFS) id=hfs; expected='HFS.so' ;;
        Filesystem-HFSPlus) id=hfsplus; expected='HFS+.so' ;;
        Filesystem-HPFS) id=hpfs; expected='HPFS.so' ;;
        Filesystem-JFS) id=jfs; expected='JFS.so' ;;
        Filesystem-Minix1) id=minix1; expected='Minix 1.so' ;;
        Filesystem-Minix2) id=minix2; expected='Minix 2.so' ;;
        Filesystem-Minix3) id=minix3; expected='Minix 3.so' ;;
        Filesystem-NILFS2) id=nilfs2; expected='NILFS2.so' ;;
        Filesystem-NTFS) id=ntfs; expected='NTFS.so' ;;
        Filesystem-OCFS2) id=ocfs2; expected='OCFS2.so' ;;
        Filesystem-OFS) id=ofs; expected='OFS.so' ;;
        Filesystem-OMFS) id=omfs; expected='OMFS.so' ;;
        Filesystem-PFS3) id=pfs3; expected='PFS3.so' ;;
        Filesystem-QNX4) id=qnx4; expected='QNX4.so' ;;
        Filesystem-QNX6) id=qnx6; expected='QNX6.so' ;;
        Filesystem-ReiserFS) id=reiserfs; expected='ReiserFS.so' ;;
        Filesystem-SFS) id=sfs; expected='SFS.so' ;;
        Filesystem-SFS2) id=sfs2; expected='SFS2.so' ;;
        Filesystem-Swap0) id=swap0; expected='Swap 0.so' ;;
        Filesystem-Swap1) id=swap; expected='Swap 1.so' ;;
        Filesystem-SysV-R4) id=sysv; expected='SysV.so' ;;
        Filesystem-UDF) id=udf; expected='UDF.so' ;;
        Filesystem-UFS1) id=ufs1; expected='UFS1.so' ;;
        Filesystem-UFS2) id=ufs2; expected='UFS2.so' ;;
        Filesystem-VMFS) id=vmfs; expected='VMFS.so' ;;
        Filesystem-VMFS6) id=vmfs6; expected='VMFS6.so' ;;
        Filesystem-XFS4) id=xfs4; expected='XFS 4.so' ;;
        Filesystem-XFS5) id=xfs; expected='XFS 5.so' ;;
        Filesystem-ZFS) id=zfs; expected='ZFS.so' ;;
        Filesystem-exFAT) id=exfat; expected='exFAT.so' ;;
        *) echo "Unknown repository: $repo" >&2; exit 1 ;;
    esac
    [[ ${modules[0]##*/} == "$expected" ]]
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
