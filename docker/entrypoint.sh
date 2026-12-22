#!/bin/bash
# The user dev gets the uid / gid of the owner of /work: files made in the
# container belong to the user of the host.
set -e
if [ "$(id -u)" = 0 ]; then
  U=${HOST_UID:-$(stat -c %u /work)}; G=${HOST_GID:-$(stat -c %g /work)}
  if [ "$U" = 0 ]; then U=1000; G=1000; fi            # Docker Desktop shows root
  [ "$(id -g dev)" = "$G" ] || groupmod -o -g "$G" dev
  [ "$(id -u dev)" = "$U" ] || usermod -o -u "$U" dev >/dev/null
  if [ "$(stat -c %u:%g /home/dev)" != "$U:$G" ]; then chown -R "$U:$G" /home/dev; fi
  if [ -d /dev/bus/usb ]; then                        # ST-Link: the groups of the USB devices
    for g in $(find /dev/bus/usb -type c -printf '%G\n' | sort -u); do
      [ "$g" = 0 ] || { getent group "$g" >/dev/null || groupadd -g "$g" "usb$g"; usermod -aG "$g" dev; }
    done
  fi
  T=/usr/share/kicad/template; K=/home/dev/.config/kicad  # KiCad: the global library tables, else DRC / ERC find no libraries
  if [ -f $T/sym-lib-table ]; then
    K=$K/$(kicad-cli version 2>/dev/null | grep -oE '^[0-9]+\.[0-9]+' || echo 10.0)
    for t in sym-lib-table fp-lib-table; do
      [ -e "$K/$t" ] || gosu dev install -D -m 644 "$T/$t" "$K/$t" || true
    done
  fi
  gosu dev test -w /work || echo "УВАГА: /work недоступний для запису (власник $(stat -c %U:%G /work))" >&2
  export HOME=/home/dev USER=dev
  exec gosu dev "$@"
fi
exec "$@"
