# Yol Haritası (gerçek durum)

| Sürüm | Hedef | Durum |
|---|---|---|
| 0.0.1 | Boot edilebilir kernel, framebuffer, kesmeler, bellek, klavye/fare, ramfs, Terminal+Shell, Desktop, Live+Recovery | ✅ bu sürüm |
| 0.0.2 | Kendi VMM/paging, APIC, ACPI (güç yönetimi) | ⏳ |
| 0.0.5 | Scheduler, thread, context switch | ⏳ |
| 0.0.6 | Disk sürücüleri (AHCI/NVMe), ORBFS (journaling), FAT32/ISO9660 okuma | ⏳ |
| 0.0.7 | Userspace, syscall, ELF yükleyici | ⏳ |
| 0.0.9 | OPM (.orpkg) | ⏳ |
| 0.3–0.4 | Compositor, File Manager, Settings, Text Editor... | ⏳ |
| 0.5 | Ağ (Ethernet, ARP, IPv4, UDP, TCP, DNS, DHCP) | ⏳ |
| 0.6 | Grafik Installer (gerçek disk işlemleri) | ⏳ |
| 1.0 | Kararlı genel sürüm | ⏳ |

Not: Tek terminal ilkesi korunur; Live, kurulu sistem ve Recovery aynı ORBIX Terminal/Shell'i kullanır.
