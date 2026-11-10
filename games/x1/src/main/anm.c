#include "common.h"
#include "shared.h"
#include "anm.h"
#include "fcv2.h"

#define FCV_MAGIC 0x00564346
#define ANM_WAITING 2
#define ANM_LOOP 8
#define ANM_FINISHED 0x1000
#define ANM_RESTART 0x1010
#define ANM_RESET_BOUNDS 0x40000
#define ANM_DEFAULT_FRAME_DURATION 0.033333335f
#define ANM_TIME_FRAME_DURATION 0.033333335f
#define ANM_TIME_SPEED 0.033333335f
#define ANM_PACK_FRAME_DURATION 0.033333335f
#define ANM_PACK_CLOCK_SPEED 0.033333335f
#define ANM_TIME_INTERP_FRAME_DURATION 0.033333335f
#define ANM_TIME_INTERP_CLOCK_SPEED 0.033333335f
#define ANM_RESET_FRAME_DURATION 0.033333335f
#define ANM_RESET_CLOCK_SPEED 0.033333335f
#define ANM_ADVANCE_ENTRY 0x20000
#define ANM_PAUSED 0x80000
#define ANM_DATA_INDEX_MASK 0xFF /* clock->current_data_id: entry index in the pack */
#define ANM_DATA_BANK_MASK 0x700 /* clock->current_data_id: bank bits kept when the index advances */

/*
 * Returns the address of the curve set of entry 'index', or 0 for an empty slot. The entry
 * table holds offsets, and this is the one place that turns an offset into an address: it
 * adds the pack's address and, in a format 2 pack, data_offset, which skips the prefix word
 * in front of each curve set. The original did this once for the whole table and wrote the
 * addresses back into the file.
 */
static FpkAnimationEntry *fpkEntryAt(FpkFcvPack *pack, int index) {
    u32 offset = pack->entries[index];

    if (offset == 0) {
        return 0;
    }
    if (pack->format == 2) {
        offset += pack->data_offset;
    }
    return (FpkAnimationEntry *)((u8 *)pack + offset);
}

/* The slot table follows the entry table. Only format 3 packs have one: in a format 2 pack
 * the same bytes are the prefix word and the start of the first curve set, and the original
 * read them as slots all the same. */
static FpkAnimationAttributeSlot *fpkSlotAt(FpkFcvPack *pack, int index) {
    FpkAnimationAttributeSlot *attribute_slots = (FpkAnimationAttributeSlot *)&pack->entries[pack->entry_count];

    return &attribute_slots[index];
}

/*
 * Returns the entry at clock->current_data_id's index in an FPK pack and stores
 * that entry's attribute index in clock->attribute_index. An FCV pack is
 * returned as the entry itself.
 */
FpkAnimationEntry *x1_ANM_getEntry(AnmClock *clock, FpkFcvPack *pack) {
    u32 signature;
    int entry_count;
    int data_index;

    data_index = clock->current_data_id & ANM_DATA_INDEX_MASK;
    if (pack != 0) {
        signature = pack->magic;
        if ((signature & FPK_MAGIC_MASK) == FPK_MAGIC) {
            entry_count = pack->entry_count;
            if (data_index >= 0 && data_index < entry_count) {
                clock->attribute_index = fpkSlotAt(pack, data_index)->attribute_index;
                return fpkEntryAt(pack, data_index);
            }
        } else if ((signature & FPK_MAGIC_MASK) == FCV_MAGIC) {
            clock->attribute_index = 0;
            return (FpkAnimationEntry *)pack;
        }
    }
    return 0;
}

/*
 * Returns entry 'index' of an FPK pack. An FCV pack is returned as is; a null
 * pack, an unknown magic or an out-of-range index gives 0.
 */
void *x1_PACK_getEntry(FpkFcvPack *pack, int index) {
    int signature;

    if (pack != 0) {
        signature = pack->magic & FPK_MAGIC_MASK;
        if (signature == FPK_MAGIC) {
            if (index >= 0 && index < pack->entry_count) {
                return fpkEntryAt(pack, index);
            }
        } else if (signature == FCV_MAGIC) {
            return pack;
        }
    }
    return 0;
}

/*
 * Returns attribute 'index' of an FPK pack, from the table that follows its
 * entries. An FCV pack gives 0. The original returned the 32-bit word of the
 * table as if it were an address. This returns the address of that word in the
 * pack, since the word itself is a slot number and not a place in memory.
 */
void *x1_PACK_getAttr(FpkFcvPack *pack, int index) {
    int signature;

    if (pack != 0) {
        signature = pack->magic & FPK_MAGIC_MASK;
        if (signature == FPK_MAGIC) {
            if (index >= 0 && index < pack->entry_count) {
                return fpkSlotAt(pack, index);
            }
        } else if (signature == FCV_MAGIC) {
            return 0;
        }
    }
    return 0;
}

/*
 * The original turned the addresses of a relocated FPK pack back into offsets
 * from base_address here and cleared the mark in the magic word. A pack is
 * never changed now, so nothing is left to undo. Returns the pack for an FCV
 * pack, otherwise 0, as before.
 */
void *x1_PACK_unlink(FpkFcvPack *pack, int base_address) {
    (void)base_address;
    if (pack != 0) {
        if ((pack->magic & FPK_MAGIC_MASK) == FPK_MAGIC) {
            return 0;
        }
        if ((pack->magic & FPK_MAGIC_MASK) == FCV_MAGIC) {
            return pack;
        }
    }
    return 0;
}

/*
 * Returns the entry count of an FPK pack. An FCV pack counts as 1; a null pack
 * or an unknown magic gives 0. In the original this function could also be the
 * first to relocate a pack, and it then added data_offset to the entries of a
 * format 3 pack as well, which would have moved every entry by four bytes. It
 * was only ever called on packs that were relocated already. With nothing
 * relocated, that case no longer exists.
 */
u32 x1_PACK_getSize(FpkFcvPack *pack) {
    u32 signature;

    if (pack != 0) {
        signature = pack->magic & FPK_MAGIC_MASK;
        if (signature == FPK_MAGIC) {
            return (u32)pack->entry_count;
        }
        if (signature == FCV_MAGIC) {
            return 1;
        }
    }
    return 0;
}

/*
 * Starts default playback on the entry at state->entry_index of the pack and
 * clears ANM_FINISHED. Sets the speed to the default frame duration, the limits
 * to the entry's first and last frames and the frame to its first frame.
 * Returns the entry, or 0 when the pack has none at that index.
 */
FpkAnimationEntry *x1_ANM_resetDefault(AnmDefaultState *state, FpkFcvPack *pack) {
    float frame;
    float frame_duration;
    FpkAnimationEntry *entry;

    entry = x1_PACK_getEntry(pack, state->entry_index);
    frame_duration = ANM_DEFAULT_FRAME_DURATION;
    state->flags &= ~ANM_FINISHED;
    if (entry != 0) {
        u16 first_frame = entry->first_frame;
        u16 last_frame = entry->last_frame;
        state->speed = frame_duration;
        frame = first_frame * frame_duration;
        state->forward_limit = last_frame * frame_duration;
        state->reverse_limit = frame;
        state->frame = frame;
    }
    return entry;
}

/*
 * Restarts a time-driven clock on its current entry and clears ANM_RESTART. The
 * limits come from the entry, or from its FCV2 playback range when there is one,
 * and the reset bounds come from the reset range or the limits. The frame goes
 * to the start of the playback direction. Returns the entry, or 0.
 */
FpkAnimationEntry *x1_ANM_resetTime(AnmClock *clock) {
    FCV2Pack attributes;
    const FcvPlaybackRange *playback_range;
    const FcvPlaybackRange *reset_range;
    FpkAnimationEntry *entry;
    float frame_duration;
    float speed;

    entry = clock->entry;
    clock->flags &= ~ANM_RESTART;
    if (entry != 0) {
        frame_duration = ANM_TIME_FRAME_DURATION;
        clock->reverse_limit = entry->first_frame * frame_duration;
        clock->forward_limit = entry->last_frame * frame_duration;
        if (entry->format >= 2) {
            attributes.attribute_id = clock->attribute_index;
            x1_FCV2_readAttribute(&attributes, &entry->attributes);
            playback_range = attributes.attribute_flagged;
            reset_range = attributes.attribute_unflagged;
            if (playback_range != 0) {
                clock->reverse_limit = playback_range->first_frame * frame_duration;
                clock->forward_limit = playback_range->last_frame * frame_duration;
                clock->speed = playback_range->speed * 0.03125f * frame_duration;
            }
            if (reset_range != 0) {
                u16 first_frame = reset_range->first_frame;
                u16 last_frame = reset_range->last_frame;
                clock->reset_high = last_frame * frame_duration;
                clock->reset_low = first_frame * frame_duration;
            } else {
                clock->reset_low = clock->reverse_limit;
                clock->reset_high = clock->forward_limit;
            }
            clock->attribute_data = attributes.curve_attribute;
        }
        speed = clock->speed;
        if (speed == 0.0f) {
            speed = ANM_TIME_SPEED;
            clock->speed = speed;
        }
        if (speed >= 0.0f) {
            clock->frame = clock->reverse_limit;
        } else {
            clock->frame = clock->forward_limit;
        }
    }
    return entry;
}

/*
 * Fetches the pack entry at clock->current_data_id into clock->entry and starts
 * playback on it with the pack frame duration. When flags bit 0 is set, the
 * clock also waits (ANM_WAITING) until its frame passes loop_limit, which is
 * wait_duration past the start frame. Returns the entry, or 0.
 */
FpkAnimationEntry *x1_ANM_resetPack(AnmClock *clock) {
    FCV2Pack attributes;
    const FcvPlaybackRange *playback_range;
    const FcvPlaybackRange *reset_range;
    FpkAnimationEntry *entry;
    float frame_duration;
    float speed;

    entry = x1_ANM_getEntry(clock, clock->pack);
    clock->entry = entry;
    clock->flags &= ~ANM_FINISHED;
    if (entry != 0) {
        frame_duration = ANM_PACK_FRAME_DURATION;
        clock->reverse_limit = entry->first_frame * frame_duration;
        clock->forward_limit = entry->last_frame * frame_duration;
        if (entry->format >= 2) {
            attributes.attribute_id = clock->attribute_index;
            x1_FCV2_readAttribute(&attributes, &entry->attributes);
            playback_range = attributes.attribute_flagged;
            reset_range = attributes.attribute_unflagged;
            if (playback_range != 0) {
                clock->reverse_limit = playback_range->first_frame * frame_duration;
                clock->forward_limit = playback_range->last_frame * frame_duration;
                clock->speed = playback_range->speed * 0.03125f * frame_duration;
            }
            if (reset_range != 0) {
                u16 first_frame = reset_range->first_frame;
                u16 last_frame = reset_range->last_frame;
                clock->reset_high = last_frame * frame_duration;
                clock->reset_low = first_frame * frame_duration;
            } else {
                clock->reset_low = clock->reverse_limit;
                clock->reset_high = clock->forward_limit;
            }
            clock->attribute_data = attributes.curve_attribute;
        }
        speed = clock->speed;
        if (speed == 0.0f) {
            clock->speed = ANM_PACK_CLOCK_SPEED;
            speed = clock->speed;
        }
        if (speed >= 0.0f) {
            clock->frame = clock->reverse_limit;
        } else {
            clock->frame = clock->forward_limit;
        }
        if (clock->flags & 1) {
            clock->flags |= ANM_WAITING;
            if (speed >= 0.0f) {
                clock->loop_limit = clock->reverse_limit + clock->wait_duration;
            } else {
                clock->loop_limit = clock->reverse_limit - clock->wait_duration;
            }
        }
    }
    return entry;
}

/*
 * Restarts the clock's current entry for interpolated time playback. It sets up
 * the limits, reset bounds, speed and frame as ANM_resetPack does, with the
 * interpolated time frame duration, and clears ANM_RESTART. Returns the entry,
 * or 0.
 */
FpkAnimationEntry *x1_ANM_resetTimeInterp(AnmClock *clock) {
    FCV2Pack attributes;
    const FcvPlaybackRange *playback_range;
    const FcvPlaybackRange *reset_range;
    FpkAnimationEntry *entry;
    float frame_duration;
    float speed;

    entry = clock->entry;
    clock->flags &= ~ANM_RESTART;
    if (entry != 0) {
        frame_duration = ANM_TIME_INTERP_FRAME_DURATION;
        clock->reverse_limit = entry->first_frame * frame_duration;
        clock->forward_limit = entry->last_frame * frame_duration;
        if (entry->format >= 2) {
            attributes.attribute_id = clock->attribute_index;
            x1_FCV2_readAttribute(&attributes, &entry->attributes);
            playback_range = attributes.attribute_flagged;
            reset_range = attributes.attribute_unflagged;
            if (playback_range != 0) {
                clock->reverse_limit = playback_range->first_frame * frame_duration;
                clock->forward_limit = playback_range->last_frame * frame_duration;
                clock->speed = playback_range->speed * 0.03125f * frame_duration;
            }
            if (reset_range != 0) {
                u16 first_frame = reset_range->first_frame;
                u16 last_frame = reset_range->last_frame;
                clock->reset_high = last_frame * frame_duration;
                clock->reset_low = first_frame * frame_duration;
            } else {
                clock->reset_low = clock->reverse_limit;
                clock->reset_high = clock->forward_limit;
            }
            clock->attribute_data = attributes.curve_attribute;
        }
        speed = clock->speed;
        if (speed == 0.0f) {
            clock->speed = ANM_TIME_INTERP_CLOCK_SPEED;
            speed = clock->speed;
        }
        if (speed >= 0.0f) {
            clock->frame = clock->reverse_limit;
        } else {
            clock->frame = clock->forward_limit;
        }
        if (clock->flags & 1) {
            clock->flags |= ANM_WAITING;
            if (speed >= 0.0f) {
                clock->loop_limit = clock->reverse_limit + clock->wait_duration;
            } else {
                clock->loop_limit = clock->reverse_limit - clock->wait_duration;
            }
        }
    }
    return entry;
}

/*
 * Sets clock->pack to pack and starts playback on the entry at
 * clock->current_data_id, set up as ANM_resetPack does but with the reset frame
 * duration. ANM_update calls it to move on to the next entry. Returns the entry,
 * or 0.
 */
FpkAnimationEntry *x1_ANM_reset(AnmClock *clock, FpkFcvPack *pack) {
    FCV2Pack attributes;
    const FcvPlaybackRange *playback_range;
    const FcvPlaybackRange *reset_range;
    FpkAnimationEntry *entry;
    float frame_duration;
    float speed;

    clock->pack = pack;
    entry = x1_ANM_getEntry(clock, pack);
    clock->entry = entry;
    clock->flags &= ~ANM_FINISHED;
    if (entry != 0) {
        frame_duration = ANM_RESET_FRAME_DURATION;
        clock->reverse_limit = entry->first_frame * frame_duration;
        clock->forward_limit = entry->last_frame * frame_duration;
        if (entry->format >= 2) {
            attributes.attribute_id = clock->attribute_index;
            x1_FCV2_readAttribute(&attributes, &entry->attributes);
            playback_range = attributes.attribute_flagged;
            reset_range = attributes.attribute_unflagged;
            if (playback_range != 0) {
                clock->reverse_limit = playback_range->first_frame * frame_duration;
                clock->forward_limit = playback_range->last_frame * frame_duration;
                clock->speed = playback_range->speed * 0.03125f * frame_duration;
            }
            if (reset_range != 0) {
                u16 first_frame = reset_range->first_frame;
                u16 last_frame = reset_range->last_frame;
                clock->reset_high = last_frame * frame_duration;
                clock->reset_low = first_frame * frame_duration;
            } else {
                clock->reset_low = clock->reverse_limit;
                clock->reset_high = clock->forward_limit;
            }
            clock->attribute_data = attributes.curve_attribute;
        }
        speed = clock->speed;
        if (speed == 0.0f) {
            clock->speed = ANM_RESET_CLOCK_SPEED;
            speed = clock->speed;
        }
        if (speed >= 0.0f) {
            clock->frame = clock->reverse_limit;
        } else {
            clock->frame = clock->forward_limit;
        }
        if (clock->flags & 1) {
            clock->flags |= ANM_WAITING;
            if (speed >= 0.0f) {
                clock->loop_limit = clock->reverse_limit + clock->wait_duration;
            } else {
                clock->loop_limit = clock->reverse_limit - clock->wait_duration;
            }
        }
    }
    return entry;
}

/*
 * Advances a clock by its speed unless it is paused, then applies its limits.
 * A waiting clock only checks whether the wait is over. At the end of the range
 * the clock loops (ANM_LOOP) or finishes, and with ANM_ADVANCE_ENTRY it moves to
 * the next entry of the pack.
 */
void x1_ANM_update(AnmClock *clock) {
    u32 flags = clock->flags;
    float speed = clock->speed;

    if (!(flags & ANM_PAUSED)) {
        clock->frame += speed;
    }
    /* While waiting, the clock only checks whether the frame has passed loop_limit. */
    if (flags & ANM_WAITING) {
        if (speed >= 0.0f) {
            float frame = clock->frame;
            if (clock->loop_limit < frame) {
                clock->flags = flags & ~ANM_WAITING;
            }
        } else {
            float frame = clock->frame;
            if (frame < clock->loop_limit) {
                clock->flags = flags & ~ANM_WAITING;
            }
        }
        return;
    }
    /* Forward playback ends when the frame passes forward_limit. */
    if (speed >= 0.0f) {
        if (clock->forward_limit < clock->frame) {
            if (flags & ANM_LOOP) {
                clock->flags = flags | ANM_RESTART;
                clock->frame = clock->reverse_limit;
                if (clock->flags & ANM_RESET_BOUNDS) {
                    clock->reverse_limit = clock->reset_low;
                    clock->forward_limit = clock->reset_high;
                    clock->frame = clock->reset_low;
                }
            } else {
                clock->frame = clock->forward_limit;
                clock->flags = flags | ANM_FINISHED;
            }
            /* Move to the next entry of the pack, keeping the bank bits, and restart on it. */
            if (clock->flags & ANM_ADVANCE_ENTRY) {
                int entry_count = x1_PACK_getSize(clock->pack);
                u16 current_data_id = clock->current_data_id;
                int data_index = (current_data_id & ANM_DATA_INDEX_MASK) + 1;
                int data_bank = current_data_id & ANM_DATA_BANK_MASK;
                if (data_index >= entry_count) {
                    data_index = 0;
                }
                clock->current_data_id = data_index | data_bank;
                x1_ANM_reset(clock, clock->pack);
                return;
            }
        }
    } else if (clock->frame < clock->reverse_limit) {
        if (flags & ANM_LOOP) {
            clock->flags = flags | ANM_RESTART;
            clock->frame = clock->forward_limit;
            if (clock->flags & ANM_RESET_BOUNDS) {
                clock->forward_limit = clock->reset_high;
                clock->reverse_limit = clock->reset_low;
                clock->frame = clock->reset_high;
            }
        } else {
            clock->frame = clock->reverse_limit;
            clock->flags = flags | ANM_FINISHED;
        }
        if (clock->flags & ANM_ADVANCE_ENTRY) {
            int entry_count = x1_PACK_getSize(clock->pack);
            u16 current_data_id = clock->current_data_id;
            int data_index = (current_data_id & ANM_DATA_INDEX_MASK) + 1;
            int data_bank = current_data_id & ANM_DATA_BANK_MASK;
            if (data_index >= entry_count) {
                data_index = 0;
            }
            clock->current_data_id = data_index | data_bank;
            x1_ANM_reset(clock, clock->pack);
            return;
        }
    }
}

/*
 * Moves a clock's frame forward by elapsed time, in place of its speed, and
 * applies the same wait, loop and finish limits as ANM_update. It does not move
 * to the next pack entry.
 */
void x1_ANM_updateTime(AnmClock *clock, float elapsed) {
    float frame = clock->frame + elapsed;
    u32 flags = clock->flags;

    clock->frame = frame;
    if (flags & ANM_WAITING) {
        if (clock->speed >= 0.0f) {
            if (clock->loop_limit < frame) {
                clock->flags = flags & ~ANM_WAITING;
            }
        } else if (frame < clock->loop_limit) {
            clock->flags = flags & ~ANM_WAITING;
        }
        return;
    }

    if (clock->speed >= 0.0f) {
        if (clock->forward_limit < frame) {
            if (flags & ANM_LOOP) {
                clock->flags = flags | ANM_RESTART;
                clock->frame = clock->reverse_limit;
                if (clock->flags & ANM_RESET_BOUNDS) {
                    clock->reverse_limit = clock->reset_low;
                    clock->forward_limit = clock->reset_high;
                    clock->frame = clock->reset_low;
                }
            } else {
                clock->frame = clock->forward_limit;
                clock->flags = flags | ANM_FINISHED;
            }
        }
    } else if (frame < clock->reverse_limit) {
        if (flags & ANM_LOOP) {
            clock->flags = flags | ANM_RESTART;
            clock->frame = clock->forward_limit;
            if (clock->flags & ANM_RESET_BOUNDS) {
                clock->forward_limit = clock->reset_high;
                clock->reverse_limit = clock->reset_low;
                clock->frame = clock->reset_high;
            }
        } else {
            clock->frame = clock->reverse_limit;
            clock->flags = flags | ANM_FINISHED;
        }
    }
}
