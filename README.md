<p align="center"><img src="assets/orbix-logo.png" width="120" alt="ORBIX"></p>

# ORBIX

> ORBIX is an independent 64-bit operating system built from the ground up, featuring a custom kernel, native terminal, package manager, live environment and graphical desktop.

**Durum: v0.0.1 "Genesis" — erken geliştirme.** Bu belge neyin çalıştığını ve neyin çalışmadığını açıkça belirtir.

## Şu an gerçekten çalışanlar (QEMU BIOS + UEFI'de test edilir)

| Bileşen | Durum |
|---|---|
| x86_64 monolithic kernel (C + Assembly), Limine ile önyükleme | ✅ |
| GDT/TSS/IDT, istisna yönetimi, PIC, PIT (100 Hz) | ✅ |
| Fiziksel bellek yöneticisi (bitmap) + kernel heap | ✅ |
| Seri port günlüğü, kernel log, panic ekranı | ✅ |
| PS/2 klavye ve fare, RTC | ✅ |
| Framebuffer grafik katmanı, ORBIX logosu | ✅ |
| **ORBIX Terminal + ORBIX Shell** (tek terminal; Live ve Recovery'de aynı) | ✅ geçmiş, Tab tamamlama, sözdizimi renklendirme, `\|` (`find`,`count`), `>` / `>>` |
| RAM dosya sistemi (dizinler, dosyalar) | ✅ geçici |
| ORBIX Desktop: üst çubuk, dock, sürüklenebilir pencereler, koyu/açık tema | ✅ |
| Uygulamalar: Terminal, **Files**, **Text Editor**, **Calculator**, **Settings**, System Monitor, **Hardware Info** (hepsi gerçek çalışır; şimdilik kernel içinde) | ✅ |
| Kenar yumuşatmalı font, 1920x1080 | ✅ |
| PCI bus taraması (cihaz listesi, `hardware pci`), CPU özellikleri | ✅ yalnızca algılama |
| Live Mode / Recovery Mode (Limine boot menüsünden) | ✅ |

## Gerçekten çalışanlar (yeni)

* **Ağ:** e1000 sürücüsü (polling), ARP, IPv4, ICMP ping, statik IP. `network status/ping/configure`
* **Disk:** AHCI/SATA algılama (IDENTIFY) ve **salt-okunur** sektör okuma. `disk list`, `disk read <disk> <lba>`
* **Scheduler:** çekirdek thread'leri, PIT ile preemptive round-robin, tek CPU. `process spawn/list/kill/info` (userspace/ring 3 yok)
* **ORBFS v1:** SATA diske kalıcı, düz isim alanlı dosya sistemi (disk yazma dahil). `orbfs format <disk> --yes`, `mount`, `list`, `save`, `load`, `remove`. Alt dizin, journal ve silinen alanın geri kazanımı yok.
* **Installer (UEFI):** `install <disk> --yes` SATA diske MBR + FAT32 ESP + Limine + çekirdek yazar; disk ISO'suz UEFI ile açılır (QEMU/OVMF'de test edildi). Grafik installer, BIOS boot ve bölümleme seçenekleri yok. Gerçek donanımda denenmedi.
* **Ağ (genişledi):** UDP, DHCP istemcisi (`network dhcp`, QEMU'da doğrulandı), DNS A sorgusu (`network resolve`, sorgu gidiyor; sandbox'ta internet olmadığı için çözüm doğrulanamadı).
* **Yeni pencereler:** Task Manager (Ctrl+Alt+K, thread listesi + End Task), Help Center (Ctrl+Alt+U), Disk Utility, Network.
* **Archive Manager:** `archive create|list|extract` (ustar .tar, sıkıştırma yok).
* **OPM (yerel):** `package install <tar>|list|search|remove`. Paket = PACKAGE manifestli tar; /pkg altına açılır. Depo yok (TCP gerekir), paketler yalnızca veri taşır (userspace yok).
* **Image Viewer** (Ctrl+Alt+V, `image view <bmp>`): sıkıştırmasız 24/32 bit BMP.
* **Userspace (ring 3):** ELF64 yükleyici, `int 0x80` sistem çağrıları (write/exit/getpid/uptime), `run <elf>`. `/bin/hello`, `/bin/sysinfo`, `/bin/crash` ISO içinde; bir ring 3 programı çökerse (sayfa hatası vb.) çekirdek ayakta kalır. Tek ortak adres alanı ve aynı anda tek kullanıcı işlemi; dosya/ağ/çizim sistem çağrısı yok.
* **Kalıcı /home:** açılışta ORBFS (disk 0) varsa dosyalar `/home`'a otomatik yüklenir; `sync` değişenleri diske yazar (yeniden başlatma testiyle doğrulandı).
* Yeniden tasarlanmış logo (açık halka + uydu), kernel içinde çizilir.

## Henüz YOK (komutlar bunu açıkça söyler)

Grafik installer, BIOS ile diskten açılış, NVMe/USB sürücüleri, TCP/TLS (yani web/tarayıcı), Wi-Fi, çoklu süreç/çoklu adres alanı, SMP, APIC/ACPI, ses, kalıcı depolama. Dock'taki **Install ORBIX** penceresi bunu gösterir; hiçbir diske dokunulmaz. Ayrıntı: [ROADMAP.md](ROADMAP.md).

## ISO indirme ve çalıştırma

* GitHub → **Actions** → son başarılı `build` → Artifact **ORBIX-x86_64-ISO** → `orbix-x86_64.iso`
* Sürümler için **Releases** sayfası.

```sh
qemu-system-x86_64 -m 512M -cdrom orbix-x86_64.iso -serial stdio
```
VirtualBox: Type *Other/Unknown (64-bit)*, ≥256 MB RAM, ISO'yu optik sürücüye bağlayın. Gerçek donanım denenmedi.

Boot menüsü: **Start ORBIX Live Mode** / **Recovery Mode**. İlk komutlar: `help`, `system info`, `system status`, `file list`.

## Derleme

Bkz. [BUILD.md](BUILD.md). Kısaca: `sudo apt install build-essential xorriso qemu-system-x86 ovmf mtools` → Limine binary dalını klonla → `make iso LIMINE=<yol>` → `make test`.

## Mimari

```
boot/      Limine yapılandırması (Boot Menu)
kernel/    boot.c arch.c isr.S mem.c drivers.c gfx.c ramfs.c term.c shell.c desktop.c
tools/     genfont.py (font), qemu_test.py (otomatik boot testi)
assets/    logo
```
Kernel `-mcmodel=kernel` ile higher-half (0xffffffff80000000) adreste çalışır, Limine'ın sayfa tablolarını kullanır (kendi VMM'imiz planlanıyor). Aynı kernel iki modda açılır (`cmdline: mode=live|recovery`); Recovery, aynı Terminal/Shell'i tanılama ile tam ekran başlatır.

## Lisans
BSD-2-Clause, bkz. [LICENSE](LICENSE).
