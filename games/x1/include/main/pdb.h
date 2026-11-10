#ifndef INCLUDE_MAIN_PDB_H
#define INCLUDE_MAIN_PDB_H

#include "shared.h"

/*
 * An FL00 volume ("PDB"): a 12-byte header, then for every group its record followed by the
 * records of its entries, then the data of the entries and the names. All fields are
 * little-endian and every name and data field is an offset from the start of the volume.
 *
 * The original turned the offsets into addresses inside the loaded file on first use and
 * wrote 1 into the version field. A 64-bit address does not fit in those fields, so the port
 * leaves the file bytes as they are and adds the volume's base in the accessors below. The
 * version field stays 0.
 *
 * A volume is named by the 32-bit reference of its first byte in the game's memory range
 * (a zref carried as int, as the class database stores it). The image has to be allocated in
 * the range (x1_script_image_alloc). Every accessor checks the reference and the offsets
 * against the image and gives 0 for what lies outside.
 */
typedef struct PDBEntryRecord {
    unsigned int name;          /* +0x0: offset of the name */
    unsigned short name_length; /* +0x4: without the NUL */
    unsigned short unmodeled_06;
    unsigned int data; /* +0x8: offset of the data */
    int data_length;   /* +0xC */
} PDBEntryRecord;

/* A group's record. Its entry_count entry records follow it, then the next group. */
typedef struct PDBGroup {
    unsigned int name;          /* +0x0: offset of the name */
    unsigned short name_length; /* +0x4 */
    unsigned short entry_count; /* +0x6 */
    PDBEntryRecord entries[];
} PDBGroup;

typedef struct PDBHeader {
    unsigned int magic;
    unsigned short version;
    unsigned short group_count;
    unsigned int size; /* +0x8: the size of the whole volume */
} PDBHeader;

_Static_assert(sizeof(PDBEntryRecord) == 16, "disc layout");
_Static_assert(sizeof(PDBGroup) == 8, "disc layout");
_Static_assert(sizeof(PDBHeader) == 12, "disc layout");

/* Functions and data used by other translation units. */
const PDBEntryRecord *x1_PDB_findFile(int class_id, const char *path);
void x1_PDB_getEntry(int class_id, void **groups, int *group_count);

/* The record of the group after this one. */
const PDBGroup *x1_PDB_nextGroup(const PDBGroup *group);
/* Names of a group and of an entry, NUL-terminated in the volume. 0 when outside the volume. */
const char *x1_PDB_groupName(int class_id, const PDBGroup *group);
const char *x1_PDB_entryName(int class_id, const PDBEntryRecord *entry);
/* The data of an entry, data_length bytes. 0 when they do not lie inside the volume. */
unsigned char *x1_PDB_entryData(int class_id, const PDBEntryRecord *entry);

#endif /* INCLUDE_MAIN_PDB_H */
