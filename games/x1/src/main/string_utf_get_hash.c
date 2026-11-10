#include "common.h"
#include "string_utf_get_hash.h"
#include "main/string_utf_get_hash.h"

static int constStringCount = 0;

/* Returns the Java-style hash of the `length` bytes at `bytes`. */
int x1_StringUtf_getHash(const char *bytes, int length) {
    const unsigned char *current = (const unsigned char *)bytes;
    const unsigned char *end = current + length;
    int hash = 0;
    /* The byte is loaded into its own local before the multiply, which keeps the
       original order of the byte load and the accumulator shift. */
    unsigned char byte;

    if (current < end) {
        do {
            byte = *current;
            current++;
            hash = hash * JAVA_HASH_MULTIPLIER + byte;
        } while (current < end);
    }

    return hash;
}

/* Allocates a string object with room for `length` bytes, a header and a terminator. */
void *x1_StringUtf_create(int length) {
    return x1_xmalloc(length + VM_CONST_STRING_HEADER_SIZE + 1, VM_HEAP_STRING);
}

/* Returns the table entry equal to the `length` bytes at `bytes`, or 0 when there is none. */
ConstString *x1_findConstString(const char *bytes, int length) {
    int bucket_index = x1_StringUtf_getHash(bytes, length) & VM_HASH_MASK;
    ConstString *entry;

    /* The original read the table without this test. Nothing is interned before the table exists. */
    if (x1_constStringTable == 0)
        return 0;
    entry = x1_constStringTable[bucket_index];

    while (entry != 0) {
        if (entry->length == length) {
            if (memcmp(entry->bytes, bytes, length) == 0)
                break;
        }
        entry = entry->next;
    }

    return entry;
}

/*
 * Drops the leading entries of each bucket that were made after a heap mark. heap_boundary is
 * the payload of the last heap block that stays, or 0 when none stays. A bucket has its newest
 * entries first, so the entries to drop are at its front.
 *
 * The original compared addresses, which grew with the allocation order in its single heap.
 * The port compares positions in allocation order, which hold for a heap of several pieces.
 */
void x1_reloadConstString(void *heap_boundary) {
    ConstString **bucket = x1_constStringTable;
    int remaining = VM_HASH_LAST_BUCKET;
    size_t boundary = heap_boundary != 0 ? x1_xheap_position(heap_boundary) : 0;

    if (bucket == 0) {
        return;
    }
    if (heap_boundary == 0 || x1_xheap_position(bucket) > boundary) {
        /* The table itself lies above the mark. */
        x1_constStringTable = 0;
        return;
    }

    do {
        ConstString *entry = *bucket;

        if (entry != 0) {
            ConstString *current = entry;

            if (x1_xheap_position(current) > boundary) {
                do {
                    current = current->next;
                } while (current != 0 && x1_xheap_position(current) > boundary);
            }
            *bucket = current;
        }

        remaining--;
        bucket++;
    } while (remaining >= 0);
}

/*
 * Returns the interned string for the bytes, adding an entry when it is new.  The
 * table is created on first use.  The bytes are not copied. A negative length
 * means NUL-terminated.  Returns 0 for length 0.
 */
SceneString *x1_loadConstString(const char *bytes, int length) {
    int hash;
    int count;
    ConstString *entry;

    if (x1_constStringTable == 0) {
        ConstString **bucket;
        int remaining = VM_HASH_LAST_BUCKET;

        x1_constStringTable = x1_xmalloc(VM_HASH_BUCKETS * sizeof(ConstString *), VM_HEAP_LOOKUP_TABLE);
        bucket = &x1_constStringTable[VM_HASH_LAST_BUCKET];
        do {
            *bucket = 0;
            bucket--;
            remaining--;
        } while (remaining >= 0);
    }

    if (length == 0)
        return 0;
    if (length < 0)
        length = strlen(bytes);

    hash = x1_StringUtf_getHash(bytes, length) & VM_HASH_MASK;
    entry = x1_constStringTable[hash];
    while (entry != 0) {
        if (entry->length == length && memcmp(entry->bytes, bytes, length) == 0)
            break;
        entry = entry->next;
    }
    if (entry != 0) {
        return (SceneString *)entry;
    }

    entry = x1_xmalloc(sizeof(ConstString), VM_HEAP_STRING);
    if (entry == 0)
        return 0;
    entry->next = x1_constStringTable[hash];

    count = constStringCount;
    count++;
    entry->hash = hash;
    entry->bytes = (char *)bytes;
    entry->length = length;
    x1_constStringTable[hash] = entry;
    constStringCount = count;
    return (SceneString *)entry;
}

/* Like loadConstString, but a new entry gets its own copy of the bytes. */
SceneString *x1_loadConstString2(const char *bytes, int length) {
    unsigned int bucket_index;
    ConstString *entry;

    if (x1_constStringTable == 0) {
        ConstString **bucket;
        int remaining = VM_HASH_LAST_BUCKET;

        x1_constStringTable = x1_xmalloc(VM_HASH_BUCKETS * sizeof(ConstString *), VM_HEAP_LOOKUP_TABLE);
        bucket = &x1_constStringTable[VM_HASH_LAST_BUCKET];
        do {
            *bucket = 0;
            bucket--;
            remaining--;
        } while (remaining >= 0);
    }

    if (length == 0)
        return 0;
    if (length < 0)
        length = strlen(bytes);

    bucket_index = x1_StringUtf_getHash(bytes, length) & VM_HASH_MASK;
    entry = x1_constStringTable[bucket_index];
    while (entry != 0) {
        if (entry->length == length && memcmp(entry->bytes, bytes, length) == 0)
            break;
        entry = entry->next;
    }
    if (entry != 0)
        return (SceneString *)entry;

    entry = x1_xmalloc(length + VM_CONST_STRING_HEADER_SIZE + 1, VM_HEAP_STRING);
    if (entry == 0)
        return 0;
    entry->bytes = entry->data;
    memcpy(entry->bytes, bytes, length);
    entry->bytes[length] = '\0';
    entry->length = length;

    {
        ConstString *previous_head = x1_constStringTable[bucket_index];

        entry->hash = bucket_index;
        constStringCount++;
        entry->next = previous_head;
        x1_constStringTable[bucket_index] = entry;
    }

    return (SceneString *)entry;
}
