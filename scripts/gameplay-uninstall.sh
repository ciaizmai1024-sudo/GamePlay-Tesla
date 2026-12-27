#!/usr/bin/env sh
# Conservative uninstall: do not kill shared display, audio or Steam processes.
# Removing a mounted or unverified image is not safe.
set -eu

for a in "$@"; do
  case "$a" in
    --purge-disk)
      echo "REFUSED: automatic disk purge is disabled. Preserve the image and verified backups." >&2
      exit 3 ;;
    *) echo "Unknown arg: $a" >&2; exit 2 ;;
  esac
done

# No project-owned process registry or supported transactional installer exists.
# Do not kill processes, unmount volumes or remove files based on assumptions.
echo "REFUSED: automatic uninstall is disabled. Close GamePlay normally, back up data and use supported resource management." >&2
exit 3
