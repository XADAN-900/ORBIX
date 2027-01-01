#!/bin/sh
# live/config/package-lists içindeki paket adlarının Debian'da var olup olmadığını denetler.
# (Derleme saatler sürmeden önce yanlış paket adını yakalamak için.)  apt-cache gerektirir.
cd "$(dirname "$0")/.."
miss=0
for p in $(grep -hv '^#' live/config/package-lists/*.list.chroot | tr -s ' \n' '\n'); do
  if ! apt-cache show "$p" >/dev/null 2>&1; then echo "EKSİK PAKET: $p"; miss=1; fi
done
[ $miss -eq 0 ] && echo "Tüm paket adları geçerli." || { echo "Yukarıdaki paketleri live/config/package-lists/orbix.list.chroot içinden düzelt."; exit 1; }
