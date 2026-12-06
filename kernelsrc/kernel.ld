OUTPUT_FORMAT(elf64-x86-64)
ENTRY(kmain)

/* Program headers: the loadable chunks Limine maps, with permissions
   (4 = read, 2 = write, 1 = execute) */
PHDRS {
    limine_requests PT_LOAD FLAGS(6);  /* rw-: Limine writes responses */
    text            PT_LOAD FLAGS(5);  /* r-x */
    rodata          PT_LOAD FLAGS(4);  /* r-- */
    data            PT_LOAD FLAGS(6);  /* rw- */
}

/* xStart/xEnd symbols mark each section's virtual range so paging can map each one with its own permissions. */
SECTIONS {
    /* Top 2 GiB of the address space, which -mcmodel=kernel expects */
    . = 0xffffffff80000000;

    requestsStart = .;                 /* rw, no execute */
    .limine_requests : {
        KEEP(*(.limine_requests_start))
        KEEP(*(.limine_requests))
        KEEP(*(.limine_requests_end))
    } :limine_requests
    requestsEnd = .;

    /* Each section starts on a new page so permissions never share a page.
       Start symbols go after ALIGN, or they'd include the padding before it */
    . = ALIGN(CONSTANT(MAXPAGESIZE));
    textStart = .;                     /* read-only, executable */
    .text : { *(.text .text.*) } :text
    textEnd = .;

    . = ALIGN(CONSTANT(MAXPAGESIZE));
    rodataStart = .;                   /* read-only, no execute */
    .rodata : { *(.rodata .rodata.*) } :rodata
    rodataEnd = .;

    . = ALIGN(CONSTANT(MAXPAGESIZE));
    dataStart = .;                     /* rw, no execute: covers .data and .bss */
    .data : { *(.data .data.*) } :data

    .bss : { *(.bss .bss.*) *(COMMON) } :data
    dataEnd = .;

    /DISCARD/ : { *(.eh_frame*) *(.note .note.*) }
}