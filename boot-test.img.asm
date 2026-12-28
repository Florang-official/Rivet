bits 16
org 0x7c00
start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7c00
    sti
    mov si, message_0
    call print_string
    mov si, message_1
    call print_string
hang:
    hlt
    jmp hang
print_string:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0e
    int 0x10
    jmp print_string
.done:
    ret
message_data:
message_0: db 72, 101, 108, 108, 111, 32, 102, 114, 111, 109, 32, 82, 105, 118, 101, 116, 32, 98, 111, 111, 116, 108, 111, 97, 100, 101, 114, 33, 10
message_1: db 84, 104, 105, 115, 32, 105, 115, 32, 97, 32, 115, 105, 109, 112, 108, 101, 32, 98, 111, 111, 116, 108, 111, 97, 100, 101, 114, 32, 119, 114, 105, 116, 116, 101, 110, 32, 105, 110, 32, 82, 105, 118, 101, 116, 46, 10
times 510-($-$$) db 0
dw 0xaa55
