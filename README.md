# ORBIX

Arch Linux tabanli, hafif, XFCE masaustulu bir Linux dagitimi.

- **Indir:** Actions > en son basarili "build" > `orbix-iso`
- **USB'ye yaz:** Rufus (DD modu) veya balenaEtcher; Secure Boot kapali olmali
- **Kur:** canli masaustunde alt cubuktaki **Install** (Calamares). Disk bolumleme adimini dikkatle oku: secilen disk silinebilir.
- **Guncelle:** menuden **ORBIX Update**. Paketler `SNAPSHOT` dosyasindaki tarihe sabitlidir.
- **Geri al:** btrfs ile kurulduysa her guncellemeden once anlik goruntu alinir; **Timeshift** ile geri yuklenir. Sistem acilmiyorsa canli USB'den Timeshift calistirilir.

## Derleme
`docker run --rm --privileged -v "$PWD:/src" archlinux:latest /src/build.sh` -> `out/`

ORBIX'e ozel dosyalar BSD-2-Clause'dur; ISO'daki paketler kendi lisanslarini tasir.
Arch Linux projesiyle resmi bir bagi yoktur.
