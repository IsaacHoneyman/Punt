.intel_syntax noprefix
.section .text

.global systemCall 
systemCall:
    mov [systemCallUserRsp], rsp
    mov rsp, [systemCallKernelRsp] // point to right stack

    push qword ptr [systemCallUserRsp] 
    push rcx; push r11; push rax
    push rdi; push rsi; push rdx
    push r8; push r9;  push r10

    mov rdi, rsp
    call systemCallDispatch // result in rax

    pop r10; pop r9;  pop r8
    pop rdx; pop rsi; pop rdi;
    pop rax; pop r11; pop rcx; 
    add rsp, 8 // skip last pop, as user rsp loaded after cli

    cli
    mov rsp, [systemCallUserRsp]
    sysretq

.section .data

.global systemCallKernelRsp
systemCallKernelRsp: .quad 0
.global systemCallUserRsp
systemCallUserRsp: .quad 0