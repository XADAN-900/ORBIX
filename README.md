# ORBIX

Hafif, hizli, XFCE masaustulu bir Linux isletim sistemi.

- **Indir:** [orbix-1.0-x86_64.iso](https://github.com/XADAN-900/ORBIX/releases/download/orbix-1.0-test/orbix-1.0-x86_64.iso) (test surumu)
- **USB'ye yaz:** Rufus (DD modu) veya balenaEtcher; Secure Boot kapali olmali
- **Kur:** canli masaustunde alt cubuktaki **Install** (Calamares). Disk bolumleme adimini dikkatle oku: secilen disk silinebilir.
- **Guncelle:** menuden **ORBIX Update**. Paketler `SNAPSHOT` dosyasindaki tarihe sabitlidir.
- **Geri al:** btrfs ile kurulduysa her guncellemeden once anlik goruntu alinir; **Timeshift** ile geri yuklenir. Sistem acilmiyorsa canli USB'den Timeshift calistirilir.

## Derleme
GitHub Actions `build` is akisi ISO'yu derler, sanal makinede acar ve yayimlar.

ORBIX'e ozel dosyalar BSD-2-Clause'dur; ISO'daki paketler kendi lisanslarini tasir.
## Terminal (apt tarzi)
`sudo apt install <paket>`, `sudo apt update`, `sudo apt upgrade` (`orb` ayni komuttur); tumu: `apt help`.
