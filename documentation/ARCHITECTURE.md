# Mimari (v0.0.1)
Limine → `_start`(boot.c) → seri/GDT/IDT/PIC → PMM → heap → gfx → PIT/ramfs/klavye/fare → `sti` → Desktop (Live) veya Recovery.
Bellek: bitmap PMM (4 KiB), first-fit heap (64 MiB), HHDM üzerinden erişim. Grafik: arka tampon + tam kare flip, tamsayı kenar yumuşatma. Terminal: hücre ızgarası; Shell: `isim eylem` komutları, `|` ile filtreler, `>`/`>>` yönlendirme.
Kernel mimarisi tek adres alanlıdır; tüm bileşenler kernel modunda çalışır (userspace planlanıyor).
