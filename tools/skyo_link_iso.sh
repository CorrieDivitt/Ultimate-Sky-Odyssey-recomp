# B98: puts the disc image into a game folder: a hard link first (no extra space), a verified copy when linking fails
# (exFAT, FAT32, another drive, a file system without hard links). Sourced by tools/build_skyo_vr.sh and tools/build_skyo_flat.sh.
#   skyo_link_iso <source image> <game folder>/disc.iso
# Prints one line saying which was used. Returns 1 (and removes the partial file) when the copy fails or has the wrong size.
# An existing target of the same size is kept (a rerun, an NTFS hard link); one of another size is replaced. The target is never
# written to in place: the copy goes to <target>.part and is renamed when complete (an existing hard link may be the player's own file).
skyo_file_size() { stat -c %s "$1" 2> /dev/null || { wc -c < "$1" | tr -d ' \r\n'; }; }
skyo_link_iso() {
  local src=$1 dst=$2 want have
  [ -f "$src" ] || { echo "[skyo] disc image $src is missing" >&2; return 1; }
  want=$(skyo_file_size "$src")
  if [ -f "$dst" ] && [ "$(skyo_file_size "$dst")" = "$want" ]; then echo "[skyo] disc.iso: $dst is already there ($want bytes), kept"; return 0; fi
  rm -f "$dst" "$dst.part"
  if ln "$src" "$dst" 2> /dev/null; then echo "[skyo] disc.iso: hard link $dst"; return 0; fi
  echo "[skyo] disc.iso: hard link not possible here (exFAT / FAT32 / other drive); copying the disc image ($want bytes) to $dst"
  if cp "$src" "$dst.part"; then
    have=$(skyo_file_size "$dst.part")
    if [ "$have" = "$want" ] && mv -f "$dst.part" "$dst"; then echo "[skyo] disc.iso: copy $dst"; return 0; fi
    echo "[skyo] disc.iso: the copy has $have bytes, expected $want" >&2
  fi
  rm -f "$dst.part"
  echo "[skyo] disc.iso: could not copy $src to $dst (disk full? file too big for this file system, FAT32 stops at 4 GB?)" >&2
  return 1
}
