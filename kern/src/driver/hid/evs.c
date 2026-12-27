// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "evs.h"
#include <ext/nanotime.h>
#include <hal/clock.h>
#include <kern/kernlib.h>
#include <kpi/hid_keys.h>


enum {
    kState_Idle = 0,
    kState_Repeating,
};


void hid_evs_init(hid_evs_t* _Nonnull self)
{
    nanotime_from_ms(&self->initialKeyRepeatDelay, 300);
    nanotime_from_ms(&self->keyRepeatDelay, 100);
    self->state = kState_Idle;
}

void hid_evs_destroy(hid_evs_t* _Nullable self)
{
}

void hid_evs_reset(hid_evs_t* _Nonnull self)
{
    self->state = kState_Idle;
    self->keyCode = 0;
    self->keyFlags = 0;
}

bool hid_evs_get_next_repeat(const hid_evs_t* _Nonnull self, nanotime_t* _Nonnull pOutDeadline, hid_key_t* _Nonnull pOutKeyCode)
{
    if (self->state != kState_Repeating) {
        return false;
    }

    *pOutDeadline = self->nextEventTime;
    *pOutKeyCode = self->keyCode;
    return true;
}

// Returns true if the given key should be auto-repeated
static bool shouldAutoRepeatKeyCode(hid_key_t keyCode)
{
    // Everything except:
    // - modifier keys
    // - caps lock
    // - tab, return, esc
    // - some function keys (print screen, etc)
    // - key controller messages (errors)
    switch (keyCode) {
        case KEY_LEFTCTRL:
        case KEY_LEFTSHIFT:
        case KEY_LEFTALT:
        case KEY_LEFTMETA:
        case KEY_RIGHTCTRL:
        case KEY_RIGHTSHIFT:
        case KEY_RIGHTALT:
        case KEY_RIGHTMETA:

        case KEY_CAPSLOCK:

        case KEY_TAB:
        case KEY_ENTER:
        case KEY_KPENTER:
        case KEY_ESC:

        case KEY_SYSRQ:
        case KEY_SCROLLLOCK:
        case KEY_NUMLOCK:
        case KEY_PAUSE:
        case KEY_INSERT:
        case KEY_POWER:
        case KEY_COMPOSE:
        case KEY_OPEN:
        case KEY_HELP:
        case KEY_PROPS:
        case KEY_FRONT:
        case KEY_STOP:
        case KEY_AGAIN:
        case KEY_UNDO:
        case KEY_CUT:
        case KEY_COPY:
        case KEY_PASTE:
        case KEY_FIND:
        case KEY_MUTE:

        case KEY_RO:
        case KEY_KATAKANAHIRAGANA:
        case KEY_YEN:
        case KEY_HENKAN:
        case KEY_MUHENKAN:
        case KEY_HANGEUL:
        case KEY_HANJA:
        case KEY_KATAKANA:
        case KEY_HIRAGANA:
        case KEY_ZENKAKUHANKAKU:

        case KEY_MEDIA_PLAYPAUSE:
        case KEY_MEDIA_STOPCD:
        case KEY_MEDIA_EJECTCD:
        case KEY_MEDIA_MUTE:
        case KEY_MEDIA_WWW:
        case KEY_MEDIA_STOP:
        case KEY_MEDIA_FIND:
        case KEY_MEDIA_EDIT:
        case KEY_MEDIA_SLEEP:
        case KEY_MEDIA_COFFEE:
        case KEY_MEDIA_REFRESH:
        case KEY_MEDIA_CALC: 

        case KEY_NONE:
        case KEY_ERR_OVF:
        case KEY_ERR_POST:
        case KEY_ERR_UNDEF:
            return false;
            
        default:
            return true;
    }
}
// Returns true and fills in 'result' if a key repeat is due. Does not consume
// the key repeat. Call _key_repeat_consume() to do this.
static bool _key_repeat_due(hid_evs_t* _Nonnull self, const nanotime_t* _Nonnull now, hid_evs_res_t* _Nonnull result)
{
    if (nanotime_ge(now, &self->nextEventTime)) {
        result->deadline = self->nextEventTime;
        result->flags = self->keyFlags;
        result->keyCode = self->keyCode;
        return true;
    }
    else {
        return false;
    }
}

// Consumes the due key repeat by moving the time of the next key repeat past
// 'now'. Repeats which were missed because nobody was asking for events are
// skipped.
static void _key_repeat_consume(hid_evs_t* _Nonnull self, const nanotime_t* _Nonnull now)
{
    nanotime_add(&self->nextEventTime, &self->nextEventTime, &self->keyRepeatDelay);
    if (nanotime_le(&self->nextEventTime, now)) {
        nanotime_add(&self->nextEventTime, now, &self->keyRepeatDelay);
    }
}

hid_action_t hid_evs_tickle(hid_evs_t* _Nonnull self, const hid_event_t* _Nullable evt, hid_evs_res_t* _Nonnull result)
{
    const int evtType = (evt) ? evt->type : -1;
    nanotime_t now;
    int r;

    switch (evtType) {
        case HID_EVENT_KEY_DOWN:
            if (shouldAutoRepeatKeyCode(evt->data.key.keyCode)) {
                self->state = kState_Repeating;
                self->keyFlags = evt->data.key.flags;
                self->keyCode = evt->data.key.keyCode;
                clock_gettime(g_mono_clock, &now);
                nanotime_add(&self->nextEventTime, &now, &self->initialKeyRepeatDelay);
            }
            else {
                self->state = kState_Idle;
            }
            r = HIDSynth_UseEvent;
            break;

        case HID_EVENT_KEY_UP:
            if (self->state == kState_Repeating && self->keyCode == evt->data.key.keyCode) {
                self->state = kState_Idle;
            }
            r = HIDSynth_UseEvent;
            break;

        case HID_EVENT_FLAGS_CHANGED:
            if (self->state == kState_Repeating && self->keyFlags != evt->data.flags.flags) {
                self->state = kState_Idle;
            }
            r = HIDSynth_UseEvent;
            break;

        default:    // All other event types or null event type
            if (self->state == kState_Repeating) {
                clock_gettime(g_mono_clock, &now);

                if (_key_repeat_due(self, &now, result)) {
                    // Deliver the older of the two. Consume the repeat only if
                    // we deliver it. Otherwise it will be delivered next time
                    if (evtType == -1 || nanotime_lt(&result->deadline, &evt->eventTime)) {
                        _key_repeat_consume(self, &now);
                        r = HIDSynth_MakeRepeat;
                    }
                    else {
                        r = HIDSynth_UseEvent;
                    }
                }
                else {
                    if (evtType >= 0) {
                        r = HIDSynth_UseEvent;
                    }
                    else {
                        result->deadline = self->nextEventTime;
                        r = HIDSynth_TimedWait;
                    }
                }
            }
            else {
                r = (evtType >= 0) ? HIDSynth_UseEvent : HIDSynth_Wait;
            }
            break;
    }

    return r;
}
