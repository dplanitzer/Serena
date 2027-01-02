/* The kernel that is loaded from disk. Linked for address 0 and relocated to its
   final address at boot time. Text, data and bss are one contiguous block. The
   boot block jumps to the first byte of the text segment. */
SECTIONS {
    . = 0x0;

    .text :
        { __text = . ; kickstart_asm*.o(CODE) cpu_vectors*.o(CODE) *(CODE) ;
          . = ALIGN(4) ; __etext = . ; }

    .data :
        { __data = . ; *(DATA) ;
          . = ALIGN(4) ; __class = . ; *(__class) __eclass = . ; __edata = . ; }

    /* Not stored in the file. The kernel clears it at boot time */
    .bss (NOLOAD) :
        { __bss = . ; *(BSS) __ebss = . ; }
}
