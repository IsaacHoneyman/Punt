.intel_syntax noprefix
.section .text

.global switchTo // switch tasks
switchTo: // push all callee saved 
    push rbx; push rbp; push r12
    push r13; push r14; push r15
    mov [rdi], rsp // save stack pointer
    mov rsp, rsi  // new stack 
    pop r15; pop r14; pop r13
    pop r12; pop rbp; pop rbx
    ret 

.global taskTrampoline // setup a task so it looks like its been switched away from
taskTrampoline:
    sti // enable interrupts
    call rbx // entry task
    call taskExit // if the task is actually finished
    ud2 // will cause invalid opcode, we should never reach here