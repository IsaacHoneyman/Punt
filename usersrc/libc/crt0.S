.intel_syntax noprefix
.section .text

.global entry
entry:
    xor ebp, ebp // 0 frame pointer, so backtrace doesnt go past this point
    mov rdi, rsp // point to args
    call start_main // call C main function
    movsxd rdi, eax // main returns value to eax, exit takes code in rdi
    xor eax, eax // exit (sys call 0)
    syscall
    ud2
