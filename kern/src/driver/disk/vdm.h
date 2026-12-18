//
//  vdm.h
//  kernel
//
//  Created by Dietmar Planitzer on 5/11/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef vdm_h
#define vdm_h

#include <kern/kernlib.h>
#include <kpi/types.h>

#define VDM_TYPE_RAM        0   /* R/W RAM disk */
#define VDM_TYPE_REF_ROM    1   /* ROM disk which references static & constant data */


// Creates a virtual disk with 'sectorCount' sectors of size 'sectorSize' and
// publishes it under 'name'. 'image' holds the contents of the first
// 'imageSectorCount' sectors of the disk. All other sectors read as zero.
// 'imageSectorCount' must be <= 'sectorCount'. A RAM disk copies the image and
// 'image' may be NULL (with 'imageSectorCount' 0); a ROM disk references the
// image, which has to stay valid for the lifetime of the disk.
extern errno_t vdm_create_disk(int type, const char* _Nonnull name, size_t sectorSize, scnt_t sectorCount, const void* _Nullable image, scnt_t imageSectorCount);

#endif /* vdm_h */
