// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "ldr_gemdos.h"
#include <string.h>
#include <ext/limits.h>
#include <ext/math.h>
#include <hal/cpu.h>
#include <hal/sys_desc.h>
#include <handler/Handler.h>
#include <machine/cpu.h>


// Applies the relocation information at 'reloc_base' to the text and data
// segments starting at 'txt_base'. 'reloc_size' is the size of the relocation
// information in bytes and it must be >= 4. 'txt_data_size' is the combined size
// of the text and data segments. Every location that is to be relocated must lie
// entirely inside the text and data segments and the relocation information must
// be terminated by a 0 byte. Returns ENOEXEC if the relocation information is
// malformed.
static errno_t _gemdos_reloc(uint8_t* _Nonnull reloc_base, size_t reloc_size, uint8_t* _Nonnull txt_base, size_t txt_data_size)
{
    const uint32_t firstRelocOffset = *((uint32_t*)reloc_base);

    if (firstRelocOffset == 0) {
        return EOK;
    }
    if (txt_data_size < sizeof(uint32_t)) {
        return ENOEXEC;
    }

    const size_t maxLocOffset = txt_data_size - sizeof(uint32_t);
    const uint32_t offset = (uint32_t)txt_base;
    const uint8_t* p = reloc_base + sizeof(uint32_t);
    const uint8_t* ep = reloc_base + reloc_size;
    size_t locOffset = firstRelocOffset;

    if (locOffset > maxLocOffset) {
        return ENOEXEC;
    }
    *((uint32_t*) (txt_base + locOffset)) += offset;

    for (;;) {
        if (p >= ep) {
            // Missing terminator
            return ENOEXEC;
        }

        const uint8_t b = *p++;

        switch (b) {
            case 0:
                return EOK;

            case 1:
                locOffset += 254;
                if (locOffset > maxLocOffset) {
                    return ENOEXEC;
                }
                break;

            default:
                locOffset += b;
                if (locOffset > maxLocOffset) {
                    return ENOEXEC;
                }
                *((uint32_t*) (txt_base + locOffset)) += offset;
                break;
        }
    }
}

// Reads exactly 'nbytes' bytes. A read returns fewer bytes and no error if it fails
// after it has read some data. The next read then returns the actual error, e.g.
// ENOMEDIUM if the disk was removed.
static errno_t _read_fully(HandlerRef _Nonnull fp, uint8_t* _Nonnull buf, ssize_t nbytes)
{
    decl_try_err();

    while (nbytes > 0) {
        ssize_t nBytesRead;

        err = Handler_Read(fp, 0, buf, nbytes, &nBytesRead);
        if (err != EOK) {
            break;
        }
        if (nBytesRead == 0) {
            // The file is shorter than expected
            err = EIO;
            break;
        }

        buf += nBytesRead;
        nbytes -= nBytesRead;
    }

    return err;
}

errno_t ldr_gemdos_load(proc_img_t* _Nonnull self)
{
    decl_try_err();
    HandlerRef fp = self->file;
    const gemdos_hdr_t* hdr = (const gemdos_hdr_t*)self->prefix_buf;
    off_t fileOffset;

//    printf("magic: %hx\n", hdr->magic);
//    printf("text: %d\n", hdr->text_size);
//    printf("data: %d\n", hdr->data_size);
//    printf("bss: %d\n", hdr->bss_size);
//    printf("symbols: %d\n", hdr->symbol_table_size);
//    printf("file-size: %lld\n", fileSize);
//    while(true);


    // Validate the header (somewhat anyway)
    if (self->prefix_length < sizeof(gemdos_hdr_t)) {
        throw(ENOEXEC);
    }

    if (hdr->magic != GEMDOS_EXEC_MAGIC) {
        throw(ENOEXEC);
    }
    if (hdr->text_size <= 0) {
        throw(ENOEXEC);
    }
    if (hdr->data_size < 0
        || hdr->bss_size < 0
        || hdr->symbol_table_size < 0) {
        throw(ENOEXEC);  // these fields are really unsigned
    }
    if (hdr->is_absolute != 0) {
        throw(ENOEXEC);
    }


    // Validate the segment sizes against the file size. The file is laid out
    // like this: header, text, data, symbol table, relocation information. The
    // math is done in 64bit off_t because the sum of the 32bit header fields may
    // not fit in a size_t.
    const off_t file_size = self->file_attr.size;
    const off_t hdr_txt_data_size = (off_t)hdr->text_size + (off_t)hdr->data_size + (off_t)sizeof(gemdos_hdr_t);
    const off_t reloc_offset = hdr_txt_data_size + (off_t)hdr->symbol_table_size;

    if (reloc_offset > file_size) {
        throw(ENOEXEC);
    }

    const off_t reloc_size64 = file_size - reloc_offset;
    if (reloc_size64 < (off_t)sizeof(uint32_t)) {
        // The relocation information starts with a 32bit offset which is 0 if
        // there is nothing to relocate
        throw(ENOEXEC);
    }

    // The relocation information is loaded into the BSS segment and the BSS
    // segment is cleared after the relocation has been applied
    const off_t bss_or_reloc_size = (reloc_size64 > (off_t)hdr->bss_size) ? reloc_size64 : (off_t)hdr->bss_size;
    const off_t nbytes_to_alloc64 = hdr_txt_data_size + bss_or_reloc_size;
    if (nbytes_to_alloc64 > (off_t)SSIZE_MAX - (off_t)(CPU_PAGE_SIZE - 1)) {
        throw(ENOMEM);
    }


    // Allocate the text, data and BSS segments
    const size_t nbytes_to_read = (size_t)hdr_txt_data_size;
    const size_t reloc_size = (size_t)reloc_size64;
    const size_t nbytes_to_alloc = __Ceil_PowerOf2((size_t)nbytes_to_alloc64, CPU_PAGE_SIZE);
    uint8_t* img_base = NULL;
    try(AddressSpace_Allocate(&self->as, nbytes_to_alloc, (void**)&img_base));


    // Read the executable header, text and data segments into memory
    try(Handler_Seek(fp, 0ll, NULL, SEEK_SET));
    try(_read_fully(fp, img_base, (ssize_t)nbytes_to_read));


    // Read the relocation information into memory
    uint8_t* reloc_base = img_base + nbytes_to_read;
    try(Handler_Seek(fp, reloc_offset, NULL, SEEK_SET));
    try(_read_fully(fp, reloc_base, (ssize_t)reloc_size));


    // Relocate the executable
    uint8_t* txt_base = img_base + sizeof(gemdos_hdr_t);
    try(_gemdos_reloc(reloc_base, reloc_size, txt_base, nbytes_to_read - sizeof(gemdos_hdr_t)));


    // Initialize the BSS segment
    memset(img_base + nbytes_to_read, 0, hdr->bss_size);


    // The instruction cache may still hold code of a process that has used the same
    // memory before
    cpu_flush_instruction_cache(cpu_68k_family(g_sys_desc->cpu_subtype));


    // Return the result pointers
    self->base = img_base; 
    self->entry_point = txt_base;
    self->txt_base = (char*)txt_base;

catch:
    return err;
}
