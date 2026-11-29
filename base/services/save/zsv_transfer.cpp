/* Moving a game's saves between its store and the console's memory cards (zohar/zsv_transfer.h). */
#include "zohar/zsv_transfer.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

int zsv_transfer_slot_of(const ZsvTransfer *game, const char *folder_name) {
    if (!game || !folder_name)
        return -1;
    const size_t length = std::strlen(game->folder_prefix);
    if (std::strncmp(folder_name, game->folder_prefix, length) != 0)
        return -1;
    const char *digits = folder_name + length;
    if (digits[0] < '0' || digits[0] > '9' || digits[1] < '0' || digits[1] > '9' || digits[2] != 0)
        return -1;
    const int slot = (digits[0] - '0') * 10 + (digits[1] - '0');
    return slot >= game->slot_first && slot < game->slot_first + game->slot_count ? slot : -1;
}

void zsv_transfer_folder_name(const ZsvTransfer *game, int slot, char *name) {
    std::snprintf(name, 33, "%s%c%c", game->folder_prefix, '0' + (slot / 10) % 10, '0' + slot % 10);
}

int zsv_transfer_import(const ZsvTransfer *game, ZsvStore *store, const char *source, int overwrite,
                        ZsvTransferReport *report) {
    std::memset(report, 0, sizeof(*report));
    if (!game || !store || !source)
        return Z_ERROR_INVALID_ARGUMENT;
    ZsvCardReadInfo info = {};
    int error = Z_OK;
    ZsvCard *card = zsv_card_read(source, &info, &error);
    report->format = info.format;
    report->pages_corrected = info.pages_corrected;
    report->pages_unreadable = info.pages_unreadable;
    report->checksum = info.checksum;
    std::snprintf(report->message, sizeof(report->message), "%s", info.message);
    if (!card)
        return error;
    for (int i = 0; i < zsv_card_folder_count(card); i++) {
        const ZsvCardFolder *folder = zsv_card_folder(card, i);
        const int slot = zsv_transfer_slot_of(game, folder->name);
        if (slot < 0 || report->entry_count >= ZSV_TRANSFER_MAX_SLOTS) {
            report->folders_other++;
            continue;
        }
        ZsvTransferEntry &entry = report->entries[report->entry_count++];
        std::snprintf(entry.folder, sizeof(entry.folder), "%s", folder->name);
        entry.slot = slot;
        /* The block is the file named like its folder. */
        const ZsvCardFile *data = zsv_card_folder_file(folder, folder->name);
        if (!data) {
            entry.result = Z_ERROR_FORMAT;
            continue;
        }
        if (data->damaged) {
            entry.result = Z_ERROR_CORRUPT;
            continue;
        }
        entry.result = game->block_check(data->data, data->size);
        if (entry.result != Z_OK)
            continue;
        ZsvSlotInfo slot_info = {};
        if (!overwrite && zsv_slot_info(store, slot, &slot_info) == Z_OK && slot_info.state == ZSV_SLOT_VALID) {
            entry.result = Z_ERROR_BUSY;
            continue;
        }
        entry.result = zsv_slot_write(store, slot, data->data, data->size) == Z_OK ? Z_OK : Z_ERROR_IO;
        if (entry.result == Z_OK)
            report->imported++;
    }
    zsv_card_free(card);
    return Z_OK;
}

int zsv_transfer_export(const ZsvTransfer *game, ZsvStore *store, int slot, const char *target, int format,
                        const char *main_pack) {
    if (!game || !store || !target || slot < game->slot_first || slot >= game->slot_first + game->slot_count)
        return Z_ERROR_INVALID_ARGUMENT;
    if (format != ZSV_TRANSFER_PSU && format != ZSV_TRANSFER_IMAGE)
        return Z_ERROR_INVALID_ARGUMENT;
    ZsvSlotInfo slot_info = {};
    if (zsv_slot_info(store, slot, &slot_info) != Z_OK || slot_info.state == ZSV_SLOT_ABSENT)
        return Z_ERROR_NOT_FOUND;
    if (slot_info.state != ZSV_SLOT_VALID)
        return Z_ERROR_CORRUPT;
    std::vector<uint8_t> block(slot_info.size);
    int result = zsv_slot_read(store, slot, block.data(), slot_info.size);
    if (result != Z_OK)
        return result;
    result = game->block_check(block.data(), block.size());
    if (result != Z_OK)
        return result;

    ZsvCardFile files[ZSV_TRANSFER_MAX_FILES] = {};
    int count = 0;
    result = game->folder_files(main_pack, slot, block.data(), static_cast<uint32_t>(block.size()), files,
                                ZSV_TRANSFER_MAX_FILES, &count);
    if (result != Z_OK)
        return result;
    const ZsvCardTime when = zsv_card_time_from_unix(slot_info.write_time);
    ZsvCardFolder folder = {};
    zsv_transfer_folder_name(game, slot, folder.name);
    folder.mode = ZSV_CARD_MODE_SAVE_FOLDER;
    folder.created = folder.modified = when;
    for (int i = 0; i < count; i++) {
        if (files[i].data == block.data())
            std::snprintf(files[i].name, sizeof(files[i].name), "%s", folder.name);
        files[i].mode = ZSV_CARD_MODE_SAVE_FILE;
        files[i].created = files[i].modified = when;
    }
    folder.file_count = count;
    folder.files = files;
    return format == ZSV_TRANSFER_PSU ? zsv_card_write_psu(target, &folder) : zsv_card_write_image(target, &folder);
}
