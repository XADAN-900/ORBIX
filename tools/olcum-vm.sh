# ORBIX'in içinde çalışır (tools/olcum.py ram): belleği kim kullanıyor, sıkıştırma ne kazandırıyor
g() { curl -s --data-binary @- "http://10.0.2.2:8000/$1" >/dev/null; }
mem() { awk -v e="$1" '/^(MemTotal|MemFree|MemAvailable|Buffers|Cached|SwapTotal|SwapFree|AnonPages|Mapped|Shmem|Slab|SUnreclaim|KernelStack|PageTables|Percpu):/{v[$1]=int($2/1024)} END{printf "%s: kullanilan %d MB (bos+cache haric) | anon %d shmem %d cache %d slab %d/%d kstack %d pt %d percpu %d swap %d\n",e,v["MemTotal:"]-v["MemAvailable:"],v["AnonPages:"],v["Shmem:"],v["Cached:"],v["Slab:"],v["SUnreclaim:"],v["KernelStack:"],v["PageTables:"],v["Percpu:"],v["SwapTotal:"]-v["SwapFree:"]}' /proc/meminfo; awk '{printf "   zram: ham %d MB -> ram %d MB\n",$1/1048576,$3/1048576}' /sys/block/zram0/mm_stat; }
pss() { sudo sh -c 'for p in /proc/[0-9]*; do [ -r $p/smaps_rollup ] && awk -v n="$(tr "\0" " " <$p/cmdline | cut -c1-70)" "/^Pss:/{a=\$2}/^Pss_Anon:/{b=\$2}/^Pss_Shmem:/{c=\$2}/^SwapPss:/{d=\$2} END{if(a+d>1500) printf \"%6d KB anon %6d shm %6d swap %6d  %s\n\",a,b,c,d,n}" $p/smaps_rollup 2>/dev/null; done' | sort -rn | head -${1:-45}; }
{ echo "== temel"; mem baslangic; free -m; pss; echo "== servisler"; systemctl list-units --type=service --state=running --no-legend --plain | awk '{print $1}' | tr '\n' ' '; systemctl --user list-units --type=service --state=running --no-legend --plain | awk '{print $1}' | tr '\n' ' '; echo; df -m | grep -v "^udev"; cat /proc/cmdline; uname -r
  grep -E "CONFIG_(DAMON|ZRAM|KSM|LRU_GEN|ZSWAP|ZSMALLOC|TRANSPARENT_HUGE|PREEMPT)[A-Z_]*=" /boot/config-$(uname -r); cat /sys/kernel/mm/lru_gen/enabled /sys/kernel/mm/transparent_hugepage/enabled /sys/block/zram0/comp_algorithm; ls /sys/module/damon_reclaim/parameters 2>/dev/null; lsmod | sort -k2 -rn | head -14; sudo slabtop -o -s c | head -18; sudo ls /sys/fs/cgroup; } 2>&1 | g
# 1) soğuk sayfaları zram'e it
sudo swapon --show | g
for s in system.slice user.slice; do sudo sh -c "echo '900M swappiness=200' > /sys/fs/cgroup/$s/memory.reclaim" 2>&1; done | g
{ echo "== reclaim sonrasi"; mem hemen; pss 14; } 2>&1 | g
sleep 45; { mem "45 sn sonra"; } | g
sleep 60; { mem "105 sn sonra"; uptime; } | g
# 2) aynı iş zram'de zstd yerine lz4 / lzo ile
echo bitti | g son
