# Changelog
## Thread, soket, tam ekran terminal, /proc
- Linux programlarinda thread (clone, futex); pthread + mutex ile denendi.
- TCP/UDP istemci soketleri ve DNS (busybox wget ile denendi). Ayni anda tek TCP baglantisi; sunucu (listen/accept) yok.
- Terminal ANSI/VT dizileri ve ham klavye modu: busybox `vi` ve `top` calisir. /proc kucuk bir alt kumedir (surec basina bellek degeri 0 gorunur).
- YOK: sinyal yakalama, is denetimi, SMP (cok cekirdek), NTFS/ext4 yazma.

## Dinamik Linux programlari ve kabuk
- Dinamik musl programlari calisir; yukleyici musl'in kendisi (MIT, third_party/musl) ve /lib'e kurulur. glibc dinamik programlari icin kutuphaneleri yok.
- fork/vfork, execve, wait, borular, dup/fcntl, yeniden adlandirma; klavye girdisi: `linux <program>` ve `sh` (statik busybox ikilisi kullanicidan).
- YOK: thread, sinyal yakalama, soket, is denetimi, tam ekran (vi, top) programlar.
- /home altindaki bir duzey klasorler de `sync` ile kalici (toplam ad en cok 31 karakter).

## Linux uyumlulugu, kullanicilar, NTFS
- Statik Linux x86-64 programlari calisir (`run <dosya>`): temel dosya/bellek/zaman cagrilari, SSE; busybox ile denendi. YOK: dinamik baglanti, fork/exec (busybox sh calismaz), thread, sinyal, soket, klavyeden girdi.
- Kullanici hesaplari: `useradd`, `userdel`, `passwd`, `su`, `whoami`, `users`. Root disindakiler yalnizca kendi /home dizinine ve /tmp'ye yazar. Okuma kisitlamasi yok. Parolalar tuzlu, tekrarli SHA-256.
- NTFS salt-okunur: `ntfs mount|ls|cat|copy`.
- Dosya siniri 1 MiB -> 8 MiB.

## 0.0.1 (userspace + kalıcı /home)
- feat: ring 3, ELF yükleyici, int 0x80, run; çökme izolasyonu
- feat: /home otomatik geri yükleme + sync; persist_test.py

## 0.0.1 (arşiv, OPM, görüntü)
- feat: tar arşiv, yerel paket yöneticisi, BMP Image Viewer

## 0.0.1 (ağ + uygulamalar)
- feat: UDP, DHCP, DNS istemcisi
- feat: Task Manager ve Help Center

## 0.0.1 (installer)
- feat: UEFI installer (MBR + FAT32 ESP + Limine + kernel), install_test.py, CI adımı

## 0.0.1 (ORBFS)
- feat: AHCI WRITE DMA EXT, ORBFS v1 (format/mount/save/load/remove), kalıcılık testi

## 0.0.1 (scheduler)
- feat: preemptive kernel-thread scheduler (context switch, round-robin, 100 Hz)
- feat: process spawn/list/kill/info gerçek veriyle; test 14 kontrol

## 0.0.1 "Genesis" (ağ + disk)
- feat: e1000 ağ sürücüsü, ARP/IPv4/ICMP, `network ping`
- feat: AHCI salt-okunur disk sürücüsü, `disk list`, `disk read`
- feat: MMIO eşleyici (vmm_map_mmio), printf `%.Ns`
- feat: yeni logo (kernel + assets)
- feat: Disk Utility (Ctrl+Alt+D) ve Network (Ctrl+Alt+N) pencereleri, gerçek veriyle
- test: QEMU testleri AHCI diski ve e1000 ile genişletildi (4 senaryo x 13 kontrol)

## 0.0.1 "Genesis" (güncelleme)
- feat: kenar yumuşatmalı font, 1920x1080
- feat: Files, Text Editor, Calculator, Settings, Hardware Info uygulamaları
- feat: PCI taraması ve CPU özellik tespiti
- feat: Ctrl+Alt+T/F/E/C/S/M/H kısayolları

## 0.0.1 "Genesis"
- feat: ilk kernel başlangıcı (Limine, higher-half, GDT/IDT/TSS)
- feat: bellek yöneticisi (PMM + heap)
- feat: framebuffer grafikleri ve ORBIX logosu
- feat: PS/2 klavye/fare, PIT, RTC
- feat: ORBIX Terminal + Shell (geçmiş, tamamlama, pipe, yönlendirme)
- feat: ORBIX Desktop (dock, pencereler, tema), System Monitor
- feat: Live Mode ve Recovery Mode
- build: GitHub Actions ile otomatik ISO derleme ve QEMU boot testi

## orb package manager
- `orb install|remove|list|search|info|update`: install by name from the repository built into the ISO (no .tar needed). Repository: primes, fib, banner (ring 3 programs), orbix-handbook, sample-images. Built by `tools/mkrepo.py`.
- `run <name>` finds programs in /bin and /pkg/*/bin.
- Online repositories still need TCP/TLS (not implemented).
- Lucide icons (ISC) via `tools/gen_icons.py`; see NOTICE.

## Network + tray
- TCP client and HTTP/1.0 client (`download <http-url> [file]`, `http get <url>`). https is refused (no TLS).
- `orb repo <url>`, `orb update`: remote package repository over HTTP (no signature check; trusted servers only). Only ORBIX-built packages work; Linux packages cannot run.
- XFCE-style top-right tray: network panel (link, IP, gateway, DNS, MAC, packets), sound icon (no audio driver: stated honestly), battery (no ACPI driver: stated honestly), clock click opens a calendar.

## Syscalls + PC speaker
- New ring 3 syscalls: 5 readfile, 6 writefile (not under /bin), 7 beep, 8 sleep_ms. `run /bin/fileio` demonstrates them.
- `beep [hz] [ms]` shell command via the PC speaker. No sound-card (HDA/AC97) driver yet.

## Network + arguments for programs
- Syscalls 9 (getargs) and 10 (http_get, http:// only): ring 3 programs get command-line arguments and can fetch pages. `run /bin/wget http://host/path`.

## PNG / JPEG
- The Image Viewer decodes PNG, JPEG, TGA and other BMP variants using the open-source stb_image library (public domain), built without floats/HDR/PSD/GIF/PNM (see kernel/stb_glue.c). `image view file.png`. Tested via `download` from a host HTTP server.

## User libc
- Ring 3 programs can link a real libc subset: musl (string.h, ctype.h, qsort, bsearch, atoi) + mpaland printf (printf/snprintf) + a small malloc/realloc/free. Built to build/user/libc.a (Makefile.libc). `run /bin/libctest` demonstrates it. No floats, no stdio files, no threads.

## Ring 3 GUI programs
- New syscalls 11-15: win_open, win_rect, win_text, present, win_event. `gui <program>` runs a user program in a background kernel thread, so the desktop keeps running while it shows its own window (one user program at a time). `gui guidemo` is the sample. Still a single shared address space; true multi-process (separate page tables) is not implemented.

## NVMe
- NVMe driver (kernel/nvme.c): admin + one I/O queue, polling, 512-byte sectors, namespace 1. Disks appear in `disk list`, ORBFS /home persistence works on NVMe (tools/persist_nvme_test.py). Not tested on real hardware; MSI-X/interrupts, multiple namespaces and 4K sectors are not supported.

## Performance / cleanup
- Hover redraw only when the mouse enters a different interactive zone (wallpaper = no redraw); idle tick every 1 s (0.25 s with Terminal/Monitor open) and clock-only ticks flip just the top bar. Far fewer 1080p frame copies.
- Developer self-test programs (hello, sysinfo, crash, fileio, libctest, guidemo) are no longer in /bin; `testprogs` installs them. Only `wget` stays.

## USB (xHCI)
- xHCI driver (kernel/usb.c): HID boot keyboard and boot mouse on root ports, polling, 32-byte contexts. USB hubs, mass storage, 64-byte-context controllers, EHCI/UHCI/OHCI are not supported. Tested with QEMU qemu-xhci (tools/usb_test.py), not on real hardware.

## Real-hardware boot robustness
- Safe Mode boot entry (`safe` cmdline): skips AHCI/NVMe/USB/network drivers. Boot splash now names the step being started, so a hang shows where. Boot wait no longer depends on the timer interrupt. xHCI BIOS->OS ownership handoff added. Troubleshooting section in INSTALL.md. Not verified on real hardware.

## Window drag speed
- While dragging a window the rest of the screen is cached once; each frame only restores the changed rectangle and redraws the dragged window (no more full-screen recomposition per mouse move).

## FAT (read-only)
- FAT12/16/32 reader (kernel/fat.c) with long file names, MBR or bare-disk volumes: `fat mount <disk>`, `fat ls [path]`, `fat cat <path>`, `fat copy <path> [name]` (copies into the ORBIX file system, files up to 1 MiB). No write support. Tested on mtools-formatted FAT16/FAT32 images (tools/fat_test.py). USB storage is still not implemented, so USB sticks cannot be read yet.

## Clipboard
- Shared clipboard (2 KiB): Editor Ctrl+C/Ctrl+X (current line) and Ctrl+V; Terminal Ctrl+Y (copy input line) and Ctrl+V; `clip [set text]` command. No mouse text selection yet.

## Turkish characters and keyboard layout
- Fonts now include c, g, dotless i, o, s, u (upper and lower case; internal codes 128-139). `keymap tr|us` switches between Turkish Q (with AltGr @ { [ ] } \ ~ |) and US (default). Text is stored with these internal single-byte codes, not UTF-8, so files written in the Editor show Turkish letters only inside ORBIX.

## USB mass storage
- xHCI Bulk-Only Transport driver (SCSI READ/WRITE(10), 512-byte sectors): USB sticks appear in `disk list` and work with `fat mount`. No hubs (plug the stick directly into a root port), no UAS-only devices, no hot-plug, one stick at a time, not tested on real hardware (tools/usbms_test.py in QEMU only).

## One big batch (open-source based)
- **FAT write**: FatFs R0.16 (ChaN) replaces the old read-only reader: FAT12/16/32 and exFAT (exFAT untested), long names, `fat put <file> <path>`, `fat mkdir`, `fat rm`. Tested with mtools-made FAT16/FAT32 images.
- **HTTPS**: BearSSL (MIT) TLS 1.0-1.2 client with certificate validation (Mozilla CA bundle, 117 anchors, tools/gen_ta.py) on our TCP; `https://` in `http get`, `download`, `wget`, `orb`; `tls addca <pem>`. Needs a correct RTC clock; TLS 1.3 unsupported; cannot reach real sites from the build sandbox (tested against a local TLS server with a test CA).
- **Audio**: Intel HDA driver (immediate-command interface), `audio`, `play <hz> [ms]`, `play file.wav` (16-bit PCM, 44.1/48 kHz). Tested in QEMU by capturing the output to a WAV (440 Hz tone verified). Not tested on real hardware.
- **ACPI**: RSDP/FADT/_S5 parsing: real power-off via PM1a, FADT reset register for reboot. No AML interpreter (no battery/thermal/sleep).
- Stale "not implemented" texts for DHCP/DNS/TCP fixed (these existed already).

## Processes, web browser, ext2/3/4
- **Multi-process**: every user program has its own address space (PML4) and kernel stack; up to 8 run concurrently (`bg <program>`, `gui <program>`), preemptive; syscalls check that user pointers are really mapped. One GUI app window at a time. No fork/exec/pipes, single CPU. tools/mp_test.py.
- **Web browser** (`browse <url>` or menu > Web Browser): text browser for http/https with links, Back, scrolling, redirects, UTF-8/Turkish letters. No CSS, JavaScript, images, forms or cookies. tools/web_test.py.
- **ext2/3/4 read-only** (`ext4 mount|ls|cat|copy`): own reader (lwext4 was not used because parts of it are GPL). Journal is not replayed. tools/ext4_test.py.
