.intel_syntax noprefix
.section .text

.macro ISR_NOERR num
    .global isr\num
isr\num:
    push 0
    push \num
    jmp isrCommon
.endm

.macro ISR_ERR num
    .global isr\num
isr\num:
    push \num
    jmp isrCommon
.endm

isrCommon:
    push rax; push rbx; push rcx; push rdx
    push rsi; push rdi; push rbp; push r8
    push r9; push r10; push r11; push r12
    push r13; push r14; push r15
    mov rdi, rsp // Pass a pointer to the saved frame as the first argument
    cld // clear direction flags
    call interruptHandler
    pop r15; pop r14; pop r13; pop r12 
    pop r11; pop r10; pop r9; pop r8 
    pop rbp; pop rdi; pop rsi; pop rdx 
    pop rcx; pop rbx; pop rax
    add rsp, 16 // drop vector and error code
    iretq // returns from interrupt

ISR_NOERR 0    // #DE  Divide Error: div/idiv by zero or result too big 
ISR_NOERR 1    // #DB  Debug: single-step / hardware breakpoints 
ISR_NOERR 2    // NMI  Non-Maskable Interrupt: hardware failure signal 
ISR_NOERR 3    // #BP  Breakpoint: int3 
ISR_NOERR 4    // #OF  Overflow: into instruction (unused in 64-bit) 
ISR_NOERR 5    // #BR  BOUND Range Exceeded (unused in 64-bit) 
ISR_NOERR 6    // #UD  Invalid Opcode: bad instruction, or ud2 
ISR_NOERR 7    // #NM  Device Not Available: FPU/SSE used while disabled 
ISR_ERR   8    // #DF  Double Fault: fault while handling a fault (error code always 0) 
ISR_NOERR 9    //      Coprocessor Segment Overrun (reserved, never fires) 
ISR_ERR   10   // #TS  Invalid TSS: error code = bad selector 
ISR_ERR   11   // #NP  Segment Not Present: loaded a selector with P = 0 
ISR_ERR   12   // #SS  Stack-Segment Fault: bad SS or non-canonical stack address 
ISR_ERR   13   // #GP  General Protection: catch-all privilege/segment violation 
ISR_ERR   14   // #PF  Page Fault: address in cr2, error code says why 
ISR_NOERR 15   //      Reserved 
ISR_NOERR 16   // #MF  x87 Floating-Point Error 
ISR_ERR   17   // #AC  Alignment Check: misaligned access with checking on 
ISR_NOERR 18   // #MC  Machine Check: internal CPU/hardware error 
ISR_NOERR 19   // #XM  SIMD Floating-Point Exception (SSE) 
ISR_NOERR 20   // #VE  Virtualization Exception 
ISR_ERR   21   // #CP  Control Protection: shadow stack / CET violation 
ISR_NOERR 22   //      Reserved 
ISR_NOERR 23   //      Reserved 
ISR_NOERR 24   //      Reserved 
ISR_NOERR 25   //      Reserved 
ISR_NOERR 26   //      Reserved 
ISR_NOERR 27   //      Reserved 
ISR_NOERR 28   // #HV  Hypervisor Injection (AMD) 
ISR_ERR   29   // #VC  VMM Communication (AMD) 
ISR_ERR   30   // #SX  Security Exception (AMD) 
ISR_NOERR 31   //      Reserved

// hardware IRQs (interrupt requests) from the PIC, remapped to 32–47; never push an error code
ISR_NOERR 32   // IRQ 0   PIT timer
ISR_NOERR 33   // IRQ 1   PS/2 keyboard
ISR_NOERR 34   // IRQ 2   cascade (slave PIC)
ISR_NOERR 35   // IRQ 3   COM2
ISR_NOERR 36   // IRQ 4   COM1
ISR_NOERR 37   // IRQ 5   LPT2 / sound card
ISR_NOERR 38   // IRQ 6   floppy disk
ISR_NOERR 39   // IRQ 7   LPT1 / spurious
ISR_NOERR 40   // IRQ 8   CMOS real-time clock
ISR_NOERR 41   // IRQ 9   free / ACPI
ISR_NOERR 42   // IRQ 10  free
ISR_NOERR 43   // IRQ 11  free
ISR_NOERR 44   // IRQ 12  PS/2 mouse
ISR_NOERR 45   // IRQ 13  FPU
ISR_NOERR 46   // IRQ 14  primary ATA disk
ISR_NOERR 47   // IRQ 15  secondary ATA disk / spurious

.section .rodata
.align 8
.global isrStubTable // emits the addresses of each interupt instruction
isrStubTable:
    .quad isr0,  isr1,  isr2,  isr3,  isr4,  isr5,  isr6,  isr7
    .quad isr8,  isr9,  isr10, isr11, isr12, isr13, isr14, isr15
    .quad isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23
    .quad isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
    .quad isr32, isr33, isr34, isr35, isr36, isr37, isr38, isr39
    .quad isr40, isr41, isr42, isr43, isr44, isr45, isr46, isr47
