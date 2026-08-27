#ifndef FIRMWARE_UPDATE_JOURNAL_H
#define FIRMWARE_UPDATE_JOURNAL_H

#include <stdint.h>

struct FirmwareUpdateJournalRecord {
    char fromVersion[16] = {0};
    char targetVersion[16] = {0};
};

bool FirmwareUpdateJournal_load(FirmwareUpdateJournalRecord &record);
bool FirmwareUpdateJournal_record(
    const char *fromVersion,
    const char *targetVersion
);
bool FirmwareUpdateJournal_clear();

#endif
