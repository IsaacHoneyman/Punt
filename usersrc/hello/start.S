.intel_syntax noprefix

.section .text
.global entry
entry:
    mov rax, 0x10                // write
    mov rdi, 1                   // fd 1 (stdout)
    mov rsi, offset msg          // address of msg, filled in by the linker
    mov rdx, msgLen              // length, worked out by the assembler
    syscall

    mov rax, 0x00                // exit
    mov rdi, 0                   // exit code
    syscall
    ud2                          // exit never returns
.section .rodata
msg:
    .ascii "Hello from userland!\n"
msgLen = . - msg