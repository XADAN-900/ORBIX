# ORBIX OS

**Yarının Teknolojisi Bugünde.**

Debian tabanlı, düşük donanımda akıcı çalışan, arayüzü baştan sona **HTML + CSS + JS** ile yazılmış masaüstü işletim sistemi.
Windows kadar kolay, macOS kadar havalı, Linux kadar minimal.

![arayüz](docs/ekran.png)

## Ne var?

**Üç arayüz, tek tıkla değişir** (Kontrol Merkezi ya da Ayarlar → Görünüm):

| Arayüz | Tarz |
|---|---|
| **Aero** (varsayılan) | Cam efektli üst çubuk, büyüyen dock, Mac tarzı pencereler |
| **Minimal** | Neredeyse görünmez çubuk, dock kenara gidince çıkar, çerçevesiz pencereler |
| **Klasik** | Altta görev çubuğu ve başlat düğmesi, Windows alışkanlığı |

**Efektler ve animasyonlar:** yaylanan pencere açılışı, dock'a doğru süzülen küçültme, kenara yaslayınca büyüyen yakalama önizlemesi, Mission Control (tüm pencereler bir bakışta), bulanık cam yüzeyler, hareketli duvar kağıdı, açılış ve kilit ekranı geçişleri, dock büyütme ve zıplama.

**Düşük donanım:** 2 çekirdek ya da 2 GB altı bellek algılanırsa *Hafif mod* kendiliğinden açılır: bulanıklık, gölge ve animasyonlar kapanır, duvar kağıdı statik gradyana döner. Ayarlar → Performans'tan elle de seçilir. Gereksiz uygulama yok; sadece Dosyalar, Terminal, Notlar, Hesap Makinesi, Sistem İzleyici, Saat, Ayarlar.

**Gerçek uygulamalar:** Firefox, Chromium ve kurduğun her Linux programı başlatıcıda kendi adı ve logosuyla görünür; kendi penceresinde açılır ve dock'ta çalışıyor olarak belirir.

**Kısayollar**

| Tuş | İş |
|---|---|
| `Ctrl+Boşluk` / `Alt+Boşluk` / `Super` | Başlatıcı ve arama (hesap makinesi de içinde: `12*7`) |
| `F3` ya da `Ctrl+↑` | Mission Control |
| `Alt+Tab` | Pencere değiştirici |
| `Super+←/→/↑/↓` | Sola / sağa yasla, büyüt, küçült |
| `Ctrl+Alt+T` | Terminal |
| `Alt+F4` | Pencereyi kapat |

**Gerçek sistem entegrasyonu** (hepsi `orbixd` üzerinden, Ayarlar ve Kontrol Merkezi'nde):

- **Terminal** gerçek bir kabuktur: `sudo apt update`, `sudo apt upgrade`, `nano`, `htop` vb. her şey çalışır. Canlı oturumda parolasız `sudo` vardır.
- **Wi-Fi:** ağları listeler, parola sorar, bağlanır/keser (NetworkManager). Broadcom, Intel, Realtek, Atheros yazılımları imajdadır.
- **Bluetooth:** aygıt arar, eşleştirir, bağlar, unutturur (BlueZ). Kulaklık ve hoparlör ses çıkışı olarak PipeWire'dan gelir.
- **Diskler:** USB bellek veya disk takılınca otomatik algılanır, bildirim gelir, otomatik bağlanır ve Dosyalar'da "Aygıtlar" altında çıkar; "Güvenle çıkar" düğmesi vardır. ext4, NTFS, exFAT ve FAT desteklenir. Sistem diskleri listede gizlidir.

**Yazılım yönetimi:** `orb` komutu Debian'ın `apt`'i üstünde sade bir kabuktur.

```
sudo orb install vlc      # kur
sudo orb remove vlc       # kaldır
orb search editör         # ara
sudo orb upgrade          # tüm sistemi güncelle
```

## Nasıl çalışır?

```
ORBIX oturumu (lightdm → orbix-session)
 ├─ openbox        yalnızca yerel uygulamalar için hafif pencere yöneticisi (ORBIX teması)
 ├─ orbixd         Python (yalnızca standart kütüphane), 127.0.0.1:7777: dosyalar, terminal (pty),
 │                 uygulama listesi, pencere listesi, ses/parlaklık/Wi-Fi, güç
 └─ Chromium       arayüzü (shell/) uygulama modunda tam ekran gösterir
```

Arayüz `shell/` içinde sıfır bağımlılıkla yazılmıştır (terminal için açık kaynak [xterm.js](https://github.com/xtermjs/xterm.js), MIT).
`orbixd` yalnız yerel adresi dinler; her açılışta rastgele token üretir ve `Host` başlığını denetler, yani bir web sitesi tarayıcıdan terminaline ulaşamaz.

## Denemek için (ISO gerekmez)

Herhangi bir Linux'ta gerçek arka ucla:

```
python3 orbixd/orbixd.py     # sonra tarayıcıda http://127.0.0.1:7777
```

Arka uç olmadan da `shell/index.html` bir web sunucusuyla açılırsa **demo modunda** çalışır (sahte dosya sistemi ve terminal).

## ISO üretmek

Debian/Ubuntu üzerinde:

```
sudo ./build.sh            # ISO: ORBIX-OS-amd64.iso
./build.sh docker          # Docker ile (debian:trixie, --privileged)
```

GitHub'da **Actions → ISO üret → Run workflow** ISO'yu bulutta derler ve artifact olarak verir; `v*` etiketi atarsan sürüm olarak yayınlar. Derlemeden önce paket adları otomatik denetlenir (`tools/check-packages.sh`).
Canlı sistem kullanıcısı `orbix`, parola yok; "ORBIX'i Kur" kısayolu Calamares kurulum sihirbazını açar.

## Klasörler

```
shell/      web arayüzü (index.html, css, js)
orbixd/     arka uç servisi
system/     imaja kopyalanan dosyalar: oturum betiği, orb, openbox ayarı ve teması, lightdm
live/       Debian live-build yapılandırması (paket listesi, kancalar)
tools/      yardımcı betikler
```

## Durum ve bilinenler

- Arayüz (3 mod, pencere yöneticisi, uygulamalar) ve `orbixd` gerçek tarayıcıda, gerçek terminal ve dosya sistemiyle test edildi. Wi-Fi, Bluetooth ve disk bölümleri, gerçek donanım yerine `nmcli`, `bluetoothctl`, `udisksctl` ve `lsblk` çıktılarını taklit eden betiklerle test edildi (ayrıştırma, hata mesajları, USB takıp çıkarma). Gerçek donanımla ilk deneme ISO açılınca yapılacak.
- **ISO henüz bir Debian makinesinde derlenip açılmadı.** Oturum betiği, openbox ayarı ve paket listesi doğru yazıldı ama ilk gerçek derlemede küçük düzeltmeler gerekebilir.
- Yerel uygulama pencerelerinin başlık çubuğu openbox'ındır (ORBIX temasıyla koyu ve düz); web arayüzünün cam pencereleri yalnızca ORBIX uygulamaları içindir.
- Sıradaki: Plymouth açılış animasyonu, yerel pencereler için daha yakın cam teması, Bluetooth yönetimi.

Lisans: bkz. `LICENSE`. © XADAN Tech
