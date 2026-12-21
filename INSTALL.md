# Kurulum

**Diske kurulum henüz uygulanmadı** (depolama sürücüsü, ORBFS ve bootloader kurulumu gerekli; ROADMAP v0.6.0). Şimdilik ORBIX yalnızca ISO'dan Live Mode / Recovery Mode olarak çalışır ve disklerinize dokunmaz.

Çalıştırma: `qemu-system-x86_64 -m 512M -cdrom orbix-x86_64.iso -serial stdio` veya ISO'yu USB'ye yazıp (`dd`) UEFI/BIOS ile açın (gerçek donanım denenmedi, kendi sorumluluğunuzda).

## Gerçek bilgisayarda açılmazsa (sorun giderme)
1. ISO'yu USB'ye **DD modunda** yaz: Rufus'ta "DD Image modu" (ISO modu değil), Etcher veya `dd` olur. Ventoy kullanıyorsan "GRUB2/normal" yerine **dd modunda aç**.
2. BIOS/UEFI ayarlarında **Secure Boot'u kapat** (ORBIX imzalı değildir). CSM/Legacy ve UEFI ikisi de denenebilir.
3. Açılış menüsünden **Safe Mode** seç: disk, USB ve ağ sürücülerini yüklemez, sadece ekran + PS/2 klavye/fare ile açılır.
4. Açılış ekranındaki **son yazı** hangi adımda takıldığını gösterir (ör. "Starting USB driver (xHCI)..."). O satırı ve bilgisayar modelini bildir.
