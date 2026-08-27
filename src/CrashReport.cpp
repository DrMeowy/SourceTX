#include "CrashReport.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp32-hal.h>
#include <lvgl.h>
#include <stddef.h>
#include <string.h>

#include "BootDiagnostics.h"
#include "DashboardClock.h"
#include "Debug.h"

namespace {

constexpr uint32_t MAGIC = 0x53545852UL;  // STXR
constexpr uint8_t VERSION = 2;
constexpr uint32_t PANIC_MAGIC = 0x53545850UL;  // STXP
constexpr uint8_t PANIC_VERSION = 1;
constexpr char NAMESPACE[] = "stx_crash";
constexpr char REPORT_KEY[] = "last";
constexpr uint32_t SAMPLE_PERIOD_MS = 500;

struct StoredReport {
    uint32_t magic;
    uint8_t version;
    uint8_t resetReason;
    uint16_t screen;
    uint32_t sequence;
    uint32_t uptimeMs;
    uint32_t freeHeapBytes;
    uint32_t minimumHeapBytes;
    uint32_t largestInternalBlockBytes;
    uint32_t freeLvglBytes;
    uint32_t largestLvglBlockBytes;
    uint8_t lvglFragmentPercent;
    uint8_t reserved[3];
    uint32_t bootCount;
    char date[20];
    char time[16];
    uint8_t panicAvailable;
    uint8_t panicCore;
    uint8_t panicFlags;
    uint8_t panicBacktraceLength;
    uint32_t panicPc;
    char panicReason[32];
    uint32_t panicBacktrace[CRASH_REPORT_BACKTRACE_MAX];
    uint32_t checksum;
};

struct PanicRecord {
    uint32_t magic;
    uint8_t version;
    uint8_t core;
    uint8_t flags;
    uint8_t backtraceLength;
    uint32_t pc;
    char reason[32];
    uint32_t backtrace[CRASH_REPORT_BACKTRACE_MAX];
    uint32_t checksum;
};

RTC_NOINIT_ATTR StoredReport rtcReports[2];
RTC_NOINIT_ATTR PanicRecord panicRecord;
CrashReportSnapshot cached;
uint32_t sequence = 0;
uint32_t lastSampleMs = 0;

uint32_t panicChecksum(const PanicRecord &record) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&record);
    uint32_t value = 2166136261UL;
    // Exclude the publish marker so the panic path can write magic last.
    for (size_t index = offsetof(PanicRecord, version);
         index < offsetof(PanicRecord, checksum); index++) {
        value ^= bytes[index];
        value *= 16777619UL;
    }
    return value;
}

bool panicValid() {
    return panicRecord.magic == PANIC_MAGIC &&
        panicRecord.version == PANIC_VERSION &&
        panicRecord.backtraceLength <= CRASH_REPORT_BACKTRACE_MAX &&
        panicRecord.checksum == panicChecksum(panicRecord);
}

void copyPanicReason(char *destination, size_t capacity, const char *source) {
    if (destination == nullptr || capacity == 0) return;
    size_t index = 0;
    if (source != nullptr) {
        for (; index + 1 < capacity && source[index] != '\0'; index++) {
            destination[index] = source[index];
        }
    }
    destination[index] = '\0';
}

// This callback runs inside the ESP32 panic path. Keep it small:
// RTC writes only, no Serial, heap, LVGL, Preferences, or locks.
void capturePanic(arduino_panic_info_t *info, void *) {
    if (info == nullptr) return;

    panicRecord.magic = 0;
    panicRecord.version = PANIC_VERSION;
    panicRecord.core = (uint8_t)info->core;
    panicRecord.flags = (info->backtrace_corrupt ? 0x01U : 0U) |
        (info->backtrace_continues ? 0x02U : 0U);
    panicRecord.backtraceLength = (uint8_t)constrain(
        (int)info->backtrace_len,
        0,
        (int)CRASH_REPORT_BACKTRACE_MAX
    );
    panicRecord.pc = (uint32_t)(uintptr_t)info->pc;
    copyPanicReason(
        panicRecord.reason,
        sizeof(panicRecord.reason),
        info->reason
    );
    for (uint8_t index = 0; index < CRASH_REPORT_BACKTRACE_MAX; index++) {
        panicRecord.backtrace[index] = index < panicRecord.backtraceLength
            ? info->backtrace[index]
            : 0;
    }
    panicRecord.checksum = panicChecksum(panicRecord);
    // Publish the magic last so an interrupted write cannot look valid.
    panicRecord.magic = PANIC_MAGIC;
}

uint32_t checksum(const StoredReport &report) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&report);
    uint32_t value = 2166136261UL;
    for (size_t index = 0; index < offsetof(StoredReport, checksum); index++) {
        value ^= bytes[index];
        value *= 16777619UL;
    }
    return value;
}

bool valid(const StoredReport &report) {
    return report.magic == MAGIC && report.version == VERSION &&
        report.checksum == checksum(report);
}

bool abnormal(esp_reset_reason_t reason) {
    return reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
        reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT ||
        reason == ESP_RST_BROWNOUT;
}

const char *reasonName(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "INT WDT";
        case ESP_RST_TASK_WDT: return "TASK WDT";
        case ESP_RST_WDT: return "WDT";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        default: return "UNKNOWN";
    }
}

const StoredReport *newestRtcReport() {
    const bool firstValid = valid(rtcReports[0]);
    const bool secondValid = valid(rtcReports[1]);
    if (!firstValid) return secondValid ? &rtcReports[1] : nullptr;
    if (!secondValid) return &rtcReports[0];
    return rtcReports[1].sequence > rtcReports[0].sequence
        ? &rtcReports[1]
        : &rtcReports[0];
}

void copyToCache(const StoredReport &report) {
    cached = CrashReportSnapshot();
    cached.available = true;
    snprintf(cached.resetReason, sizeof(cached.resetReason), "%s",
        reasonName((esp_reset_reason_t)report.resetReason));
    snprintf(cached.date, sizeof(cached.date), "%s", report.date);
    snprintf(cached.time, sizeof(cached.time), "%s", report.time);
    cached.previousUptimeMs = report.uptimeMs;
    cached.lastScreen = (UiScreen)report.screen;
    cached.freeHeapBytes = report.freeHeapBytes;
    cached.minimumHeapBytes = report.minimumHeapBytes;
    cached.largestInternalBlockBytes = report.largestInternalBlockBytes;
    cached.freeLvglBytes = report.freeLvglBytes;
    cached.largestLvglBlockBytes = report.largestLvglBlockBytes;
    cached.lvglFragmentPercent = report.lvglFragmentPercent;
    cached.bootCount = report.bootCount;
    cached.panicContextAvailable = report.panicAvailable != 0;
    cached.panicCore = report.panicCore;
    cached.panicBacktraceCorrupt = (report.panicFlags & 0x01U) != 0;
    cached.panicBacktraceContinues = (report.panicFlags & 0x02U) != 0;
    cached.panicPc = report.panicPc;
    snprintf(cached.panicReason, sizeof(cached.panicReason), "%s",
        report.panicReason);
    cached.panicBacktraceLength = report.panicBacktraceLength;
    for (uint8_t index = 0; index < CRASH_REPORT_BACKTRACE_MAX; index++) {
        cached.panicBacktrace[index] = report.panicBacktrace[index];
    }
}

void attachPanic(StoredReport &report) {
    if (!panicValid()) return;
    report.panicAvailable = 1;
    report.panicCore = panicRecord.core;
    report.panicFlags = panicRecord.flags;
    report.panicBacktraceLength = panicRecord.backtraceLength;
    report.panicPc = panicRecord.pc;
    memcpy(
        report.panicReason,
        panicRecord.reason,
        sizeof(report.panicReason)
    );
    memcpy(
        report.panicBacktrace,
        panicRecord.backtrace,
        sizeof(report.panicBacktrace)
    );
}

bool persist(const StoredReport &report) {
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    const bool saved = preferences.putBytes(
        REPORT_KEY, &report, sizeof(report)) == sizeof(report);
    preferences.end();
    return saved;
}

bool loadStored(StoredReport &report) {
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    const bool loaded = preferences.isKey(REPORT_KEY) &&
        preferences.getBytesLength(REPORT_KEY) == sizeof(report) &&
        preferences.getBytes(REPORT_KEY, &report, sizeof(report)) ==
            sizeof(report);
    preferences.end();
    return loaded && valid(report);
}

}  // namespace

void CrashReport_installPanicHandler() {
    set_arduino_panic_handler(capturePanic, nullptr);
}

void CrashReport_begin() {
    CrashReport_installPanicHandler();
    cached = CrashReportSnapshot();
    StoredReport stored = {};
    if (loadStored(stored)) copyToCache(stored);

    const esp_reset_reason_t resetReason = esp_reset_reason();
    const StoredReport *breadcrumb = newestRtcReport();
    const bool havePanic = abnormal(resetReason) && panicValid();
    if (abnormal(resetReason) && (breadcrumb != nullptr || havePanic)) {
        StoredReport report = breadcrumb != nullptr ? *breadcrumb : StoredReport();
        if (breadcrumb == nullptr) {
            report.magic = MAGIC;
            report.version = VERSION;
            report.screen = (uint16_t)SCREEN_DASHBOARD;
            report.bootCount = BootDiagnostics_snapshot().bootCount;
        }
        report.resetReason = (uint8_t)resetReason;
        report.bootCount = BootDiagnostics_snapshot().bootCount;
        attachPanic(report);
        report.checksum = checksum(report);
        if (persist(report)) {
            copyToCache(report);
            DEBUG_PRINTF(
                "[SYSTEM] Crash report saved: %s at %lums, screen %u\n",
                cached.resetReason,
                (unsigned long)cached.previousUptimeMs,
                (unsigned)cached.lastScreen
            );
            memset(&panicRecord, 0, sizeof(panicRecord));
        }
    }

    memset(rtcReports, 0, sizeof(rtcReports));
    sequence = 0;
    lastSampleMs = 0;
}

void CrashReport_update(UiScreen screen) {
    const uint32_t now = millis();
    if (lastSampleMs != 0 && now - lastSampleMs < SAMPLE_PERIOD_MS) return;
    lastSampleMs = now;

    StoredReport report = {};
    report.magic = MAGIC;
    report.version = VERSION;
    report.sequence = ++sequence;
    report.uptimeMs = now;
    report.screen = (uint16_t)screen;
    report.freeHeapBytes = ESP.getFreeHeap();
    report.minimumHeapBytes = ESP.getMinFreeHeap();
    report.largestInternalBlockBytes = heap_caps_get_largest_free_block(
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    lv_mem_monitor_t lvgl;
    lv_mem_monitor(&lvgl);
    report.freeLvglBytes = lvgl.free_size;
    report.largestLvglBlockBytes = lvgl.free_biggest_size;
    report.lvglFragmentPercent = lvgl.frag_pct;
    report.bootCount = BootDiagnostics_snapshot().bootCount;
    DashboardClock_format(
        report.time, sizeof(report.time), report.date, sizeof(report.date));
    report.checksum = checksum(report);

    const uint8_t slot = (uint8_t)(report.sequence & 1U);
    rtcReports[slot].checksum = 0;
    memcpy(&rtcReports[slot], &report, offsetof(StoredReport, checksum));
    rtcReports[slot].checksum = report.checksum;
}

CrashReportSnapshot CrashReport_snapshot() {
    return cached;
}

bool CrashReport_clear() {
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    const bool cleared = preferences.clear();
    preferences.end();
    if (cleared) {
        cached = CrashReportSnapshot();
        memset(rtcReports, 0, sizeof(rtcReports));
        memset(&panicRecord, 0, sizeof(panicRecord));
        sequence = 0;
        lastSampleMs = 0;
    }
    return cleared;
}
