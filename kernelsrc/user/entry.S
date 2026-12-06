.intel_syntax noprefix
.section .text

.global enterUser // entry user mode
enterUser:
    mov ds, cx; mov es, cx; // data segments (not used in 64 bit)
    push rcx; push rsi; 
    push 0x202; // rflags
    push rdx; push rdi;

    // clear all registers (excl rsp & rflags)
    xor rax, rax;
    xor rbx, rbx;
    xor rcx, rcx;
    xor rdx, rdx;
    xor rsi, rsi;
    xor rdi, rdi;
    xor rbp, rbp;
    xor r8, r8;
    xor r9, r9;
    xor r10, r10;
    xor r11, r11;
    xor r12, r12;
    xor r13, r13;
    xor r14, r14;
    xor r15, r15;
    iretq
    ud2 // should never happen