#include "common.h"
#include "pdb.h"
#include "main/pdb.h"
#include "x1_script_mem.h"

enum { PDB_MAGIC = 0x30304C46 };

/* Longest path PDB_findFile splits: its two buffers hold 256 bytes each. */
#define PDB_PATH_MAX 255

static char *getStrIndex(const char *string, int length, int character);

/*
 * The header of the volume at class_id (the reference of its first byte) and the number of
 * bytes of the volume that may be read, or 0 when the reference or the magic is wrong.
 */
static const PDBHeader *volumeHeader(int class_id, unsigned int *size) {
    const PDBHeader *header;
    void *pointer;

    *size = 0;
    if (x1_script_ref_check((zref)class_id, sizeof(PDBHeader), &pointer) != X1_SCRIPT_REF_OK) {
        return 0;
    }
    header = pointer;
    if (header->magic != PDB_MAGIC) {
        return 0;
    }
    if (header->size < sizeof(PDBHeader) || !x1_script_ptr_ok(header, header->size)) {
        x1_script_fault("script volume 0x%08x: its size field (%u) passes its memory", (unsigned int)class_id,
                        header->size);
        return 0;
    }
    *size = header->size;
    return header;
}

/* The bytes at offset of the volume, when length bytes and one more lie inside it. */
static const char *volumeBytes(int class_id, unsigned int offset, unsigned int length) {
    unsigned int size;
    const PDBHeader *header = volumeHeader(class_id, &size);

    if (header == 0 || offset >= size || length >= size - offset) {
        return 0;
    }
    return (const char *)header + offset;
}

/*
 * Returns the group table of the PDB at class_id (the reference of its header) and its group
 * count, or no groups when the magic does not match.
 *
 * The original also rebased the name and data offsets into pointers on the first call and
 * marked the header relocated. The offsets stay offsets here, see main/pdb.h.
 */
void x1_PDB_getEntry(int class_id, void **groups, int *group_count) {
    unsigned int size;
    const PDBHeader *header = volumeHeader(class_id, &size);

    if (header == 0) {
        *groups = 0;
        *group_count = 0;
        return;
    }

    *groups = (void *)(header + 1);
    *group_count = header->group_count;
}

const PDBGroup *x1_PDB_nextGroup(const PDBGroup *group) {
    return (const PDBGroup *)&group->entries[group->entry_count];
}

const char *x1_PDB_groupName(int class_id, const PDBGroup *group) {
    return volumeBytes(class_id, group->name, group->name_length);
}

const char *x1_PDB_entryName(int class_id, const PDBEntryRecord *entry) {
    return volumeBytes(class_id, entry->name, entry->name_length);
}

unsigned char *x1_PDB_entryData(int class_id, const PDBEntryRecord *entry) {
    unsigned int size;
    const PDBHeader *header = volumeHeader(class_id, &size);

    if (header == 0 || entry->data_length < 0 || entry->data > size ||
        (unsigned int)entry->data_length > size - entry->data) {
        return 0;
    }
    return (unsigned char *)header + entry->data;
}

/*
 * Finds the file at path in the PDB at class_id. A path without a slash is looked up in the "."
 * directory. Returns the file's entry, or 0 when it is not found.
 */
const PDBEntryRecord *x1_PDB_findFile(int class_id, const char *path) {
    char directory[256];
    char filename[256];
    char *filename_buffer;
    char *directory_end;
    unsigned int path_length;
    char *slash;
    int filename_length;
    int directory_length;
    const PDBGroup *group;
    const unsigned char *table_end;
    unsigned int volume_size;
    const PDBHeader *header;
    int group_count;
    int group_index;

    /* Split the path at its last slash into a directory and a filename. The original copied a
       path of any length into its two buffers. */
    path_length = strlen(path);
    if (path_length > PDB_PATH_MAX) {
        return 0;
    }
    slash = getStrIndex(path, path_length, '/');
    if (slash != 0) {
        directory_length = slash - path;
        filename_length = path_length - (directory_length + 1);
        strncpy(directory, path, directory_length);
        slash++;
        filename_buffer = filename;
        strncpy(filename_buffer, slash, filename_length);
    } else {
        strncpy(directory, ".", 1);
        directory_length = 1;
        filename_length = path_length;
        filename_buffer = filename;
        strncpy(filename_buffer, path, filename_length);
    }
    directory_end = &directory[directory_length];
    group_index = 0;
    *directory_end = '\0';
    filename_buffer[filename_length] = '\0';

    /* Match the directory against each group's name, then the filename against that group's entries.
       Both tests compare the stored name's length only, so a stored name matches as a prefix. */
    header = volumeHeader(class_id, &volume_size);
    if (header == 0) {
        return 0;
    }
    group = (const PDBGroup *)(header + 1);
    group_count = header->group_count;
    table_end = (const unsigned char *)header + volume_size;
    if (group_index < group_count) {
        do {
            const PDBEntryRecord *entry;
            const char *group_name;

            /* The records of this group have to lie inside the volume. */
            if ((const unsigned char *)(group + 1) > table_end ||
                (const unsigned char *)&group->entries[group->entry_count] > table_end) {
                x1_script_fault("script volume 0x%08x: its group table passes its end", (unsigned int)class_id);
                return 0;
            }
            entry = group->entries;
            group_name = x1_PDB_groupName(class_id, group);
            if (group_name != 0 && strncmp(directory, group_name, group->name_length) == 0) {
                int entries_remaining;

                entries_remaining = group->entry_count;
                while (entries_remaining > 0) {
                    const char *entry_name = x1_PDB_entryName(class_id, entry);

                    if (entry_name != 0 && strncmp(filename_buffer, entry_name, entry->name_length) == 0) {
                        return entry;
                    }
                    entry++;
                    entries_remaining--;
                }
            } else {
                entry += group->entry_count;
            }
            group = (const PDBGroup *)entry;
            group_index++;
        } while (group_index < group_count);
    }
    return 0;
}

/* Returns a pointer to the last occurrence of character in the first length bytes of string, or 0. */
static char *getStrIndex(const char *string, int length, int character) {
    while (--length >= 0) {
        x1_s64 current = string[length];

        if (current == character) {
            return (char *)&string[length];
        }
    }
    return 0;
}
