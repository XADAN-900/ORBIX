#!/usr/bin/env bash
# ORBIX ISO derleyici. Ayricalikli bir Arch Linux kapsayicisinda root olarak calisir.
set -euxo pipefail
SRC=$(cd "$(dirname "$0")" && pwd); W=/tmp/orbix; OUT=$SRC/out
DATE=$(cat "$SRC/SNAPSHOT")
MIRROR="Server=https://archive.archlinux.org/repos/$DATE/\$repo/os/\$arch"
echo "$MIRROR" > /etc/pacman.d/mirrorlist
pacman -Syyuu --noconfirm
pacman -S --noconfirm --needed archiso base-devel git sudo
# Eksik paket adlarini derlemeden once topluca bildir
missing=$(comm -23 <(sort "$SRC/packages.orbix") <( (pacman -Slq; pacman -Sgq) | sort -u))
[ -z "$missing" ] || { echo "EKSIK PAKETLER: $missing"; exit 1; }

# Calamares (kurulum sihirbazi) resmi depoda yok: AUR'dan derlenip yerel depoya konur
id builder >/dev/null 2>&1 || useradd -m builder
echo 'builder ALL=(ALL) NOPASSWD: ALL' > /etc/sudoers.d/builder
mkdir -p $W/repo
for pkg in ckbcomp calamares; do
  sudo -u builder git clone --depth 1 https://aur.archlinux.org/$pkg.git /home/builder/$pkg
  (cd /home/builder/$pkg && sudo -u builder makepkg -si --noconfirm --skippgpcheck)
  cp /home/builder/$pkg/*.pkg.tar.zst $W/repo/
done
rm -f $W/repo/*-debug-*
repo-add $W/repo/orbixlocal.db.tar.gz $W/repo/*.pkg.tar.zst

# Profil: archiso'nun resmi 'releng' profili + ORBIX katmani
cp -r /usr/share/archiso/configs/releng $W/profile
P=$W/profile; A=$P/airootfs
rm -rf $A/etc/systemd/system/*.wants/{reflector,sshd,cloud-init,cloud-final,cloud-config,hv_,vmtoolsd,vmware,vboxservice,brltty,espeakup,livecd-,iwd,systemd-networkd,ModemManager,choose-mirror,systemd-resolved}* \
  $A/etc/systemd/system/{choose-mirror,livecd-alsa-unmuter,livecd-talk}.service $A/etc/systemd/system/reflector.service.d \
  $A/etc/systemd/system/getty@tty1.service.d $A/etc/systemd/network $A/etc/systemd/system/systemd-networkd* \
  $A/etc/resolv.conf $A/etc/motd $A/root/.zlogin $A/root/.automated_script.sh
cp -a "$SRC/airootfs/." $A/
cp "$SRC/packages.orbix" $P/packages.x86_64
printf 'calamares\nckbcomp\n' >> $P/packages.x86_64
sed -i "s|^\[core\]|[orbixlocal]\nSigLevel = Optional TrustAll\nServer = file://$W/repo\n\n[core]|" $P/pacman.conf
sed -i "s|^Include = /etc/pacman.d/mirrorlist|$MIRROR|" $P/pacman.conf

# Canli sistemde ve kurulu sistemde servisler
S=$A/etc/systemd/system; mkdir -p $S/multi-user.target.wants $S/graphical.target.wants
ln -sf /usr/lib/systemd/system/graphical.target $S/default.target
ln -sf /usr/lib/systemd/system/lightdm.service $S/display-manager.service
for u in NetworkManager bluetooth earlyoom; do ln -sf /usr/lib/systemd/system/$u.service $S/multi-user.target.wants/$u.service; done
ln -sf /dev/null $S/NetworkManager-wait-online.service
rm -f $S/sysinit.target.wants/systemd-time-wait-sync.service; ln -sf /dev/null $S/systemd-time-wait-sync.service
ln -sf ../orbix-live.service $S/multi-user.target.wants/orbix-live.service
ln -sf ../orbix-report.service $S/graphical.target.wants/orbix-report.service

sed -i 's/^iso_name=.*/iso_name="orbix"/; s/^iso_label=.*/iso_label="ORBIX_$(date +%Y%m)"/; s/^iso_publisher=.*/iso_publisher="ORBIX"/; s/^iso_application=.*/iso_application="ORBIX Linux"/' $P/profiledef.sh
cat >> $P/profiledef.sh <<'EOT'
airootfs_image_type="squashfs"
airootfs_image_tool_options=('-comp' 'zstd' '-Xcompression-level' '15' '-b' '128K')
file_permissions+=(["/usr/local/bin/orbix-dock"]="0:0:755")
file_permissions+=(["/usr/local/bin/orbix-live"]="0:0:755" ["/usr/local/bin/orbix-finalize"]="0:0:755" ["/usr/local/bin/orbix-update"]="0:0:755"
  ["/usr/local/bin/orbix-report"]="0:0:755" ["/usr/local/bin/orbix-snapshot"]="0:0:755" ["/usr/local/bin/orbix-brand"]="0:0:755" ["/usr/local/bin/orb"]="0:0:755")
install_dir="orbix"
EOT
# Acilis menusu: releng'in kalabalik menusu yerine yalnizca ORBIX ve guvenli grafik
rm -rf $P/efiboot/loader/entries/* $P/syslinux/*.cfg
cp "$SRC"/boot/loader/entries/*.conf $P/efiboot/loader/entries/
cp "$SRC/boot/loader/loader.conf" $P/efiboot/loader/
cp "$SRC/boot/syslinux.cfg" "$SRC/boot/splash.png" $P/syslinux/
# Acilis animasyonu (plymouth) canli initramfs'te
sed -i 's/\budev\b/udev plymouth/' $A/etc/mkinitcpio.conf.d/archiso.conf
grep -q 'udev plymouth' $A/etc/mkinitcpio.conf.d/archiso.conf
echo 'MODULES+=(i915 gma500_gfx vmwgfx vboxvideo virtio_gpu)' >> $A/etc/mkinitcpio.conf.d/archiso.conf

mkarchiso -v -w $W/work -o "$OUT" $P
