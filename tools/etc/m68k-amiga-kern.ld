MEMORY  {
    kernel_rom (rx)  : ORIGIN = 0xfc0000, LENGTH = 256K
}

SECTIONS {
    . = 0xfc0000;

    .text :
        { __text = . ; cpu_vectors*.o(CODE) *(CODE) __etext = . ; } AT> kernel_rom
    
    .data 0x3000 : AT(LOADADDR(.text) + SIZEOF(.text))
        { __data = . ; *(DATA) ;
          . = ALIGN(4) ; __class = . ; *(__class) __eclass = . ; __edata = . ; } AT> kernel_rom
    
    .bss : AT(LOADADDR(.data) + SIZEOF(.data))
        { __bss = . ; *(BSS) __ebss = . ; } AT> kernel_rom
}
