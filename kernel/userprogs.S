.section .rodata
.global up_hello, up_hello_end, up_sysinfo, up_sysinfo_end, up_crash, up_crash_end, up_fileio, up_fileio_end, up_wget, up_wget_end, up_libctest, up_libctest_end, up_guidemo, up_guidemo_end, up_isotest, up_isotest_end
up_hello: .incbin "build/user/hello.elf"
up_hello_end:
up_sysinfo: .incbin "build/user/sysinfo.elf"
up_sysinfo_end:
up_crash: .incbin "build/user/crash.elf"
up_crash_end:
up_fileio: .incbin "build/user/fileio.elf"
up_fileio_end:
up_wget: .incbin "build/user/wget.elf"
up_wget_end:
up_libctest: .incbin "build/user/libctest.elf"
up_libctest_end:
up_guidemo: .incbin "build/user/guidemo.elf"
up_guidemo_end:
.balign 16
up_isotest: .incbin "build/user/isotest.elf"
up_isotest_end:
.global up_ldmusl, up_ldmusl_end
up_ldmusl: .incbin "third_party/musl/ld-musl-x86_64.so.1"
up_ldmusl_end:
.section .note.GNU-stack,"",@progbits
