#!/usr/bin/env bash
# Check a flash backup made by tools/onkey/backup.sh and unpack its three squashfs partitions.
# Usage: tools/extract-backup.sh <carscreen_backup folder>   -> backup/extracted/{rootfs,spsdk,spapp}
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; B="$(cd "${1:?usage: $0 <carscreen_backup folder>}" && pwd)"
[ -f "$B/99_done.txt" ] || { echo "99_done.txt missing: the backup is incomplete"; exit 1; }
(cd "$B" && sed 's|  .*/|  |' 10_md5.txt | md5sum -c --quiet) || { echo "md5 mismatch: copy the backup again"; exit 1; }
mkdir -p "$ROOT/backup/extracted"
for n in rootfs spsdk spapp; do
  f=("$B"/mtd*-$n..bin); [ -f "${f[0]}" ] || { echo "partition $n not found: not the same screen?"; exit 1; }
  rm -rf "$ROOT/backup/extracted/$n"
  unsquashfs -no-xattrs -q -n -d "$ROOT/backup/extracted/$n" "${f[0]}"
done
echo "backup OK, unpacked in backup/extracted"
