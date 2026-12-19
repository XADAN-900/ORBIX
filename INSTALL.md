# Kurulum

**Diske kurulum henüz uygulanmadı** (depolama sürücüsü, ORBFS ve bootloader kurulumu gerekli; ROADMAP v0.6.0). Şimdilik ORBIX yalnızca ISO'dan Live Mode / Recovery Mode olarak çalışır ve disklerinize dokunmaz.

Çalıştırma: `qemu-system-x86_64 -m 512M -cdrom orbix-x86_64.iso -serial stdio` veya ISO'yu USB'ye yazıp (`dd`) UEFI/BIOS ile açın (gerçek donanım denenmedi, kendi sorumluluğunuzda).
