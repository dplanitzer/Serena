// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <string.h>
#include <hal/irq.h>

// The vertical blank interrupt handler is the only one who changes the state of the
// sprites, the colors and the running Copper program. System calls put a command
// buffer on the VBL queue or leave a request behind that the handler executes on the
// next vertical blank.
//
// The handler writes colors directly to the color registers. They keep their values.
//
// It edits the running Copper program in place to change a sprite, like this:
// 1. it writes the new value to the Copper program. This is for all following frames
// 2. it writes the new value to the hardware register. This is for the current frame
// The order matters because the Copper executes the program at the same time. It has
// either written the old value before (1), and then (2) replaces it, or it writes the
// new value itself.
//
// Sprites have to be done before the sprite DMA starts in line 20, and colors and the swap of
// the front and back buffer before the display window opens in line 44.

// Limits how much work the handler does per vertical blank: a command counts as 1 and
// a CLUT command as 1 more for every 4 colors. All sprites and 32 colors together are
// less than 40. A command that changes all 256 colors of AGA uses up the whole budget,
// but it is never split. The handler continues on the next vertical blank if there's more to do.
// Note that we can't look at the beam position instead because the light pen stops the
// beam counters.
#define VBL_BUDGET  64


static irq_handler_t        g_vbl_handler;

// Submitted command buffers in the order of their submission
static cmdbuf_t* _Nullable  g_vbl_queue_first;
static cmdbuf_t* _Nullable  g_vbl_queue_last;

// Executed command buffers
static cmdbuf_t* _Nullable  g_vbl_executed;

// Bit N is set if sprite N was released
static volatile uint8_t     g_sprite_reset_pending;

// BPLCON3 with the sprite resolution for the current display mode and color bank 0
static uint16_t             g_bplcon3 = BPLCON3_DEFAULT;

// Collisions
static pid_t                g_clx_owner;        // process that has set the collision mode. 0 if none
static uint16_t             g_clx_mask;         // collisions that are possible in the current mode
static uint16_t             g_clx_data;         // all collisions since the last _gdcTakeCollisions()

// True if the front and back buffer were swapped on the current vertical blank
static bool                 g_has_swapped;

// Mouse cursor changes
static uint8_t              g_cursor_pending;   // CURSOR_CHANGED_XXX
static bool                 g_cursor_is_visible;
static int16_t              g_cursor_x;
static int16_t              g_cursor_y;
static image_t* _Nullable   g_cursor_image;


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Interrupt Context
////////////////////////////////////////////////////////////////////////////////

static void _update_sprite_ctl(sprite_channel_t* _Nonnull scp)
{
    const image_t* img = scp->image;

    if (img) {
        const uint32_t ctl = _calc_sprite_ctl(scp);

        _gdcSetSpriteControl(img, ctl >> 16, ctl & UINT16_MAX);
    }
}

static void _update_sprite_ptr(sprite_channel_t* _Nonnull scp)
{
    const uint32_t ptr = _gdcGetSpritePointer(scp);

    copper_prog_set_sprptr(g_copper_running_prog, scp->id, ptr);
    hw_chips->sprpt[scp->id] = (void*)ptr;
}

static void _bind_sprite_image(sprite_channel_t* _Nonnull scp, image_t* _Nullable img)
{
    if (scp->image != img) {
        scp->image = img;
        _update_sprite_ctl(scp);
        _update_sprite_ptr(scp);
    }
}

static void _move_sprite(sprite_channel_t* _Nonnull scp, int16_t x, int16_t y)
{
    scp->x = x;
    scp->y = y;
    _update_sprite_ctl(scp);
}

static void _show_sprite(sprite_channel_t* _Nonnull scp, bool isVisible)
{
    if (scp->isVisible != isVisible) {
        scp->isVisible = isVisible;
        _update_sprite_ptr(scp);
    }
}

static void _reset_sprites(void)
{
    for (int i = 0; i < SPRITE_COUNT; i++) {
        if ((g_sprite_reset_pending & (1 << i)) != 0) {
            sprite_channel_t* scp = &g_sprite[i];

            scp->image = NULL;
            scp->isVisible = true;
            scp->x = 0;
            scp->y = 0;
            _update_sprite_ptr(scp);
        }
    }
    g_sprite_reset_pending = 0;
}

static void _update_cursor(void)
{
    sprite_channel_t* scp = &g_sprite[MOUSE_SPRITE_PRI];

    if ((g_cursor_pending & CURSOR_CHANGED_POSITION) != 0) {
        _move_sprite(scp, g_cursor_x, g_cursor_y);
    }
    if ((g_cursor_pending & CURSOR_CHANGED_IMAGE) != 0) {
        _bind_sprite_image(scp, g_cursor_image);
    }
    if ((g_cursor_pending & CURSOR_CHANGED_VISIBILITY) != 0) {
        _show_sprite(scp, g_cursor_is_visible);
    }
    g_cursor_pending = 0;
}

void _gdcWriteColors(size_t idx, size_t count)
{
    const gd_clut_rgb8_t* clr = &g_clut[idx];

    if (!g_is_aga) {
        volatile uint16_t* reg = &hw_chips->color[idx];

        while (count > 0) {
            *reg++ = clr->hi;
            clr++;
            count--;
        }
        return;
    }


    // BPLCON3 selects which 32 colors the color registers refer to. Writing the upper 4
    // bits of the components also sets the lower 4 bits. So write the lower ones last
    while (count > 0) {
        const size_t first = idx & (COLOR_COUNT - 1);
        const size_t avail = COLOR_COUNT - first;
        const size_t n = (count < avail) ? count : avail;
        const uint16_t bplcon3 = g_bplcon3 | ((idx >> 5) << 13);
        const gd_clut_rgb8_t* clr_end = clr + n;
        const gd_clut_rgb8_t* cp;
        volatile uint16_t* reg;

        hw_chips->bplcon3 = bplcon3;
        reg = &hw_chips->color[first];
        cp = clr;
        do {
            *reg++ = cp->hi;
            cp++;
        } while (cp != clr_end);

        hw_chips->bplcon3 = bplcon3 | BPLCON3F_LOCT;
        reg = &hw_chips->color[first];
        cp = clr;
        do {
            *reg++ = cp->lo;
            cp++;
        } while (cp != clr_end);

        clr = clr_end;
        idx += n;
        count -= n;
    }
    hw_chips->bplcon3 = g_bplcon3;
}

// Gives the sprites the same horizontal resolution as the display. This applies to all
// sprites at the same time. Only supported by AGA.
static void _update_sprite_resolution(void)
{
    if (g_is_aga) {
        // 1: 320 pixels, 2: 640 pixels, 3: 1280 pixels
        g_bplcon3 = BPLCON3_DEFAULT | ((g_cur_video_config->hSprScale + 1) << 6);
        hw_chips->bplcon3 = g_bplcon3;
    }
}

static void _set_colors(size_t idx, size_t count, const gd_clut_rgb8_t* _Nonnull colors)
{
    memcpy(&g_clut[idx], colors, count * sizeof(gd_clut_rgb8_t));
    _gdcWriteColors(idx, count);
}

// The register contains the collisions since it was read the last time. This is done on every
// vertical blank. So these are the collisions of the previous frame.
static void _collect_collisions(void)
{
    g_clx_data |= hw_chips->clxdat & g_clx_mask;
}

static void _set_collision_mode(pid_t pid, const gd_collision_mode_t* _Nonnull mode)
{
    const unsigned int spr = mode->spriteMask;
    const unsigned int planes = mode->planeMask;
    const unsigned int values = mode->planeValues;

    if (g_clx_owner != pid) {
        // Forget the collisions of the previous owner and everything that has happened while
        // nobody was interested
        g_clx_owner = pid;
        g_clx_data = hw_chips->clxdat;
        g_clx_data = 0;
    }


    // The hardware reports a collision all the time if it doesn't look at any of the odd
    // planes, or any of the even planes
    g_clx_mask = CLXDATF_SPR0SPR2 | CLXDATF_SPR0SPR4 | CLXDATF_SPR0SPR6
        | CLXDATF_SPR2SPR4 | CLXDATF_SPR2SPR6 | CLXDATF_SPR4SPR6;
    if ((planes & 0x55) != 0) {
        g_clx_mask |= CLXDATF_PF1SPR0 | CLXDATF_PF1SPR2 | CLXDATF_PF1SPR4 | CLXDATF_PF1SPR6;
    }
    if ((planes & 0xaa) != 0) {
        g_clx_mask |= CLXDATF_PF2SPR0 | CLXDATF_PF2SPR2 | CLXDATF_PF2SPR4 | CLXDATF_PF2SPR6;
    }
    if ((planes & 0x55) != 0 && (planes & 0xaa) != 0) {
        g_clx_mask |= CLXDATF_PF1PF2;
    }


    // The sprites 1, 3, 5 and 7 are the bits 12 to 15
    hw_chips->clxcon = ((spr & 0x02) << 11) | ((spr & 0x08) << 10) | ((spr & 0x20) << 9) | ((spr & 0x80) << 8)
        | ((planes & 0x3f) << 6) | (values & 0x3f);
    if (g_is_aga) {
        // The planes 7 and 8. Writing CLXCON clears this register
        hw_chips->clxcon2 = (planes & 0xc0) | (values >> 6);
    }
}

static bool _has_sprite(pid_t pid)
{
    for (int i = 0; i < SPRITE_COUNT; i++) {
        if (g_sprite[i].ownerPid == pid) {
            return true;
        }
    }
    return false;
}

// Returns the sprite if it belongs to the process that has submitted the commands
static sprite_channel_t* _Nullable _get_sprite(const cmdbuf_t* _Nonnull cmdbuf, int id)
{
    if (id >= 0 && id < SPRITE_COUNT && g_sprite[id].ownerPid == cmdbuf->pool->ownerPid) {
        return &g_sprite[id];
    }
    else {
        return NULL;
    }
}

// Executes a single command and returns its costs. A command that refers to a sprite or
// color that doesn't exist has no effect. Note that the application is able to change
// the command after the preflight. So everything that could do harm is checked here.
static int _exec_cmd(const cmdbuf_t* _Nonnull cmdbuf, const gd_op_t* _Nonnull op, size_t size)
{
    switch (op->opcode) {
        case GD_OP_SPRITE_IMAGE: {
            const gd_op_sprite_image_t* ip = (const gd_op_sprite_image_t*)op;
            sprite_channel_t* scp = _get_sprite(cmdbuf, ip->spriteId);

            if (scp) {
                _bind_sprite_image(scp, cmdbuf->images[_gdcGetImageSlot(ip->imageId)]);
            }
            return 1;
        }

        case GD_OP_SPRITE_MOVE: {
            const gd_op_sprite_move_t* ip = (const gd_op_sprite_move_t*)op;
            sprite_channel_t* scp = _get_sprite(cmdbuf, ip->spriteId);

            if (scp) {
                _move_sprite(scp, ip->x, ip->y);
            }
            return 1;
        }

        case GD_OP_SPRITE_SHOW: {
            const gd_op_sprite_show_t* ip = (const gd_op_sprite_show_t*)op;
            sprite_channel_t* scp = _get_sprite(cmdbuf, ip->spriteId);

            if (scp) {
                _show_sprite(scp, ip->visible != 0);
            }
            return 1;
        }

        case GD_OP_CLUT_RGB8: {
            const gd_op_clut_rgb8_t* ip = (const gd_op_clut_rgb8_t*)op;
            const size_t idx = ip->index;
            const size_t count = ip->count;

            if (idx + count > g_clut_size || _gdcGetClutCmdSize(count) > size) {
                return 1;
            }
            _set_colors(idx, count, &ip->color[0]);
            return 1 + (count >> 2);
        }

        case GD_OP_SWAP_BUFFERS:
            g_has_swapped = copper_prog_swap_buffers(g_copper_running_prog);
            return 4;

        case GD_OP_COLLISION: {
            const gd_op_collision_t* ip = (const gd_op_collision_t*)op;
            const pid_t pid = cmdbuf->pool->ownerPid;

            if (_has_sprite(pid)) {
                _set_collision_mode(pid, &ip->mode);
            }
            return 1;
        }

        default:
            // Not for this queue
            return 1;
    }
}

// Returns true if the command buffer has to wait for the next vertical blank. A swap needs a
// complete picture, and there is at most one per vertical blank. The commands before the swap
// wait too because all changes of a command buffer should appear together.
static bool _has_to_wait(const cmdbuf_t* _Nonnull cmdbuf)
{
    return cmdbuf->hasSwap && cmdbuf->ip == cmdbuf->op
        && g_copper_running_prog->buffer[1]
        && (g_has_swapped || !_gdcIsDrawingDone(cmdbuf->seqNo));
}

// Executes the submitted command buffers. Returns true if at least one of them is done.
// A command buffer that ends without a GD_OP_END command is treated as if it would end
// with one.
static bool _exec_queue(void)
{
    bool hasExecuted = false;
    int budget = VBL_BUDGET;
    cmdbuf_t* cmdbuf;

    while ((cmdbuf = g_vbl_queue_first) != NULL) {
        const char* ip = cmdbuf->ip;

        if (_has_to_wait(cmdbuf)) {
            break;
        }

        while (ip < cmdbuf->opEnd && budget > 0) {
            const gd_op_t* op = (const gd_op_t*)ip;
            const size_t size = _gdcGetCmdSize(cmdbuf, ip);

            // The application may have changed the size after the preflight
            if (size == 0 || op->opcode == GD_OP_END) {
                ip = cmdbuf->opEnd;
                break;
            }
            if (op->opcode == GD_OP_SWAP_BUFFERS && g_has_swapped) {
                // The second swap of this command buffer
                break;
            }

            budget -= _exec_cmd(cmdbuf, op, size);
            ip += size;
        }

        cmdbuf->ip = ip;
        if (ip < cmdbuf->opEnd) {
            // Continue with this command buffer on the next vertical blank
            break;
        }


        g_vbl_queue_first = cmdbuf->next;
        if (g_vbl_queue_first == NULL) {
            g_vbl_queue_last = NULL;
        }
        cmdbuf->next = g_vbl_executed;
        g_vbl_executed = cmdbuf;
        hasExecuted = true;
    }

    return hasExecuted;
}

static void _vbl_irq(void* _Nullable arg)
{
    bool needsRetire = false;

    // This has to be done before the commands change the collision mode
    if (g_clx_owner) {
        _collect_collisions();
    }


    // Start the right Copper program before anything else is changed
    if (copper_run_field()) {
        // The display mode has changed. The resolution and position of a sprite depend on it
        _update_sprite_resolution();
        for (int i = 0; i < SPRITE_COUNT; i++) {
            _update_sprite_ctl(&g_sprite[i]);
        }
        needsRetire = true;
    }


    // Sprites that were released may have a new owner already. So do this before we
    // execute the commands of the new owner
    if (g_sprite_reset_pending) {
        _reset_sprites();
        needsRetire = true;
    }
    if (g_cursor_pending) {
        needsRetire |= (g_cursor_pending & CURSOR_CHANGED_IMAGE) != 0;
        _update_cursor();
    }
    g_has_swapped = false;
    if (g_vbl_queue_first) {
        needsRetire |= _exec_queue();
        needsRetire |= g_has_swapped;
    }


    if (needsRetire) {
        vcpu_send_signal(g_gdc_vp, SIG_RETIRE);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: System Call Context
////////////////////////////////////////////////////////////////////////////////

// Starts the vertical blank interrupt handler. Expects that the first Copper program is
// already scheduled. The first vertical blank interrupt switches to it and turns the
// DMA on.
void _gdcStartVbl(void)
{
    // Wait until the end of the current frame. A vertical blank interrupt may
    // already be pending and it would trigger as soon as we enable the interrupt
    // source. This ensures that the first program doesn't start running in the
    // middle of a frame
    chipset_wait_bof();


    g_vbl_handler.id = IRQ_ID_VBLANK;
    g_vbl_handler.priority = IRQ_PRI_HIGHEST + 4;
    g_vbl_handler.enabled = true;
    g_vbl_handler.func = _vbl_irq;
    g_vbl_handler.arg = NULL;

    irq_add_handler(&g_vbl_handler);
    irq_enable_src(IRQ_ID_VBLANK);
}

void _gdcEnqueueVblCmds(cmdbuf_t* _Nonnull cmdbuf)
{
    cmdbuf->ip = cmdbuf->op;
    cmdbuf->next = NULL;

    const unsigned sim = irq_disable();
    if (g_vbl_queue_last) {
        g_vbl_queue_last->next = cmdbuf;
    }
    else {
        g_vbl_queue_first = cmdbuf;
    }
    g_vbl_queue_last = cmdbuf;
    irq_restore(sim);
}

void _gdcDrainVblQueue(pid_t pid, const cmdpool_t* _Nullable pool)
{
    const unsigned sim = irq_disable();
    cmdbuf_t* pp = NULL;
    cmdbuf_t* cp = g_vbl_queue_first;

    while (cp) {
        cmdbuf_t* np = cp->next;

        if (cp->pool->ownerPid == pid && (pool == NULL || cp->pool == pool)) {
            if (pp) {
                pp->next = np;
            }
            else {
                g_vbl_queue_first = np;
            }
            if (np == NULL) {
                g_vbl_queue_last = pp;
            }

            cp->next = g_vbl_executed;
            g_vbl_executed = cp;
        }
        else {
            pp = cp;
        }
        cp = np;
    }
    irq_restore(sim);
}

cmdbuf_t* _Nullable _gdcTakeExecutedVblCmds(void)
{
    const unsigned sim = irq_disable();
    cmdbuf_t* cmdbuf = g_vbl_executed;

    g_vbl_executed = NULL;
    irq_restore(sim);

    return cmdbuf;
}

bool _gdcIsVblWorkPending(void)
{
    const unsigned sim = irq_disable();
    bool isPending = g_vbl_queue_first || g_vbl_executed || g_sprite_reset_pending;

    for (int i = 0; i < SPRITE_COUNT && !isPending; i++) {
        isPending = (g_sprite[i].image != g_sprite[i].retainedImage);
    }
    irq_restore(sim);

    return isPending;
}

void _gdcResetSprite(int spriteId)
{
    const unsigned sim = irq_disable();
    g_sprite_reset_pending |= (1 << spriteId);
    if (spriteId == MOUSE_SPRITE_PRI) {
        // Meant for the previous owner
        g_cursor_pending = 0;
    }
    irq_restore(sim);
}

unsigned int _gdcTakeCollisions(pid_t pid)
{
    unsigned int collisions = 0;

    const unsigned sim = irq_disable();
    if (g_clx_owner == pid) {
        collisions = g_clx_data;
        g_clx_data = 0;
    }
    irq_restore(sim);

    return collisions;
}

void _gdcStopCollisions(pid_t pid)
{
    const unsigned sim = irq_disable();
    if (g_clx_owner == pid) {
        g_clx_owner = 0;
    }
    irq_restore(sim);
}

void _gdcChangeCursor(unsigned int changes, image_t* _Nullable img, int16_t x, int16_t y, bool isVisible)
{
    const unsigned sim = irq_disable();
    if ((changes & CURSOR_CHANGED_IMAGE) != 0) {
        g_cursor_image = img;
    }
    if ((changes & CURSOR_CHANGED_POSITION) != 0) {
        g_cursor_x = x;
        g_cursor_y = y;
    }
    if ((changes & CURSOR_CHANGED_VISIBILITY) != 0) {
        g_cursor_is_visible = isVisible;
    }
    g_cursor_pending |= changes;
    irq_restore(sim);
}
