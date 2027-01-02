#!/bin/sh
# ORBIX OS ISO üretici. Debian/Ubuntu üzerinde root olarak çalıştır:  sudo ./build.sh
# Docker varsa:  ./build.sh docker   (debian:trixie konteynerinde, --privileged)
set -e
cd "$(dirname "$0")"

if [ "$1" = "docker" ]; then
  exec docker run --rm --privileged -v "$PWD":/src -w /src debian:trixie sh -c \
    "sed -i 's/^Components: main\$/Components: main contrib non-free-firmware/' /etc/apt/sources.list.d/debian.sources; apt-get update -qq && apt-get install -y -qq live-build debootstrap squashfs-tools xorriso grub-pc-bin grub-efi-amd64-bin mtools dosfstools rsync ca-certificates memtest86+ python3-yaml python3-pil zstd && ./tools/check-packages.sh && ./build.sh"
fi

[ "$(id -u)" -eq 0 ] || { echo "root olarak çalıştır: sudo ./build.sh"; exit 1; }
command -v lb >/dev/null || { echo "live-build yok: apt install live-build"; exit 1; }

# arayüz, arka uç ve sistem dosyalarını imaja göm
INC=live/config/includes.chroot
rm -rf "$INC" && mkdir -p "$INC/opt/orbix"
cp -a system/. "$INC/"
cp -a shell "$INC/opt/orbix/shell"
cp -a orbixd "$INC/opt/orbix/orbixd"
mkdir -p "$INC/usr/share/grub/themes" && cp -a live/boot/theme "$INC/usr/share/grub/themes/orbix"

# mağaza kataloğu (Debian AppStream): logolar, açıklamalar, boyutlar
python3 tools/magaza-katalog.py "$INC/usr/share/orbix/store"
# dosyaların sahibi root olmalı (depo başka bir kullanıcıyla indirilmiş olabilir)
chown -R 0:0 "$INC" && chmod -R go-w "$INC"

# açılış menüsü: tema, yapılandırma ve bellek testi ISO köküne
BIN=live/config/includes.binary
rm -rf "$BIN" && mkdir -p "$BIN/boot/grub/themes" "$BIN/boot/memtest"
cp -a live/boot/theme "$BIN/boot/grub/themes/orbix"
cp live/boot/grub.cfg.in "$BIN/boot/orbix-grub.cfg.in"
for f in /boot/memtest86+*x64.bin /boot/memtest86+*x64.efi; do [ ! -f "$f" ] || cp "$f" "$BIN/boot/memtest/memtest.${f##*.}"; done

cd live
lb clean --purge 2>/dev/null || true
sh auto/config
lb build
ls -lh ./*.iso && mv ./*.iso ../ORBIX-OS-amd64.iso && echo "Hazır: ORBIX-OS-amd64.iso"
