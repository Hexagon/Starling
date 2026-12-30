    .section .disk, "a"
    .global disk, disk_end
disk:
    .incbin "disk.img"
disk_end:
