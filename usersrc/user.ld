/* Linker script for user programs (ring 3). Every program is linked at the same fixed address;
   each has its own address space, so they never clash. */
OUTPUT_FORMAT(elf64-x86-64)
ENTRY(entry)

/* One PT_LOAD per permission set (4 = read, 2 = write, 1 = execute); the ELF loader maps
   each with these flags (USER always, RW only if writable, NX unless executable) */
PHDRS {
    text   PT_LOAD FLAGS(5);  /* r-x */
    rodata PT_LOAD FLAGS(4);  /* r-- */
    data   PT_LOAD FLAGS(6);  /* rw- (.data + .bss) */
}

SECTIONS {
    . = 0x400000; /* Page 0 stays unmapped so null pointers fault */
    .text : { *(.text .text.*) } :text
    . = ALIGN(4096); /* Each segment starts on a new page so no page needs two sets of permissions */
    .rodata : { *(.rodata .rodata.*) } :rodata

    . = ALIGN(4096);
    .data : { *(.data .data.*) } :data
    .bss  : { *(.bss .bss.*) *(COMMON) } :data

    /* Not needed at run time; .eh_frame would otherwise add bytes to a load segment.
   .debug* is kept (not loaded, but GDB needs it) */
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
