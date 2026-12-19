# Derleme

Gereksinimler (Ubuntu 24.04): `build-essential xorriso qemu-system-x86 ovmf mtools python3-pil`

```sh
git clone --depth=1 --branch=v8.x-binary https://github.com/limine-bootloader/limine.git ../limine && make -C ../limine
make iso LIMINE=../limine      # build/orbix-x86_64.iso (BIOS + UEFI, hibrit)
make run LIMINE=../limine      # QEMU'da aç
make test LIMINE=../limine     # otomatik boot testi (seri çıktı + ekran görüntüsü)
python3 tools/qemu_test.py build/orbix-x86_64.iso --uefi --recovery
```
Cross-compiler gerekmez: kernel `-ffreestanding -mno-red-zone -mcmodel=kernel -mno-sse` ile host gcc'den derlenir (x86_64 host). Font yeniden üretimi: `python3 tools/genfont.py kernel/font.c`.
