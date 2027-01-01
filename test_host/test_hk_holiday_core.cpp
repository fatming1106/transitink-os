#include "core/HkHolidayCore.h"

#include <cassert>
#include <string>

int main() {
    transitink::HkHolidayCalendar calendar;

    // Built-in HK public holidays across 2025-2027.
    assert(calendar.isPublicHoliday(20250101));
    assert(calendar.isPublicHoliday(20250129));
    assert(calendar.isPublicHoliday(20251226));
    assert(calendar.isPublicHoliday(20260403));  // Good Friday
    assert(calendar.isPublicHoliday(20260406));  // Day following Ching Ming
    assert(calendar.isPublicHoliday(20260407));  // Day following Easter Monday
    assert(calendar.isPublicHoliday(20270101));  // New Year's Day
    assert(calendar.isPublicHoliday(20270208));  // 3rd day of LNY
    assert(calendar.isPublicHoliday(20270209));  // 4th day of LNY
    assert(calendar.isPublicHoliday(20271227));  // 1st weekday after Christmas
    assert(!calendar.isPublicHoliday(20270104));  // Normal Monday
    assert(!calendar.isPublicHoliday(20260408));  // Normal Wednesday

    // Weekends (Saturday = 6, Sunday = 0) are always treated as holidays.
    assert(calendar.isHolidayOrWeekend(2027, 1, 2, 6));  // Saturday
    assert(calendar.isHolidayOrWeekend(2027, 1, 3, 0));  // Sunday
    assert(calendar.isHolidayOrWeekend(2027, 1, 1, 5));  // Friday holiday
    assert(!calendar.isHolidayOrWeekend(2027, 1, 4, 1));  // Monday working day

    // Feature toggle gate.
    assert(!calendar.isAutoUpdatePaused(false, 2027, 1, 1, 5));
    assert(!calendar.isAutoUpdatePaused(false, 2027, 1, 2, 6));
    assert(calendar.isAutoUpdatePaused(true, 2027, 1, 1, 5));
    assert(calendar.isAutoUpdatePaused(true, 2027, 1, 2, 6));
    assert(!calendar.isAutoUpdatePaused(true, 2027, 1, 4, 1));

    // Scheduled wake skips New Year's Day (Fri 2027-01-01) + Sat + Sun -> Mon 2027-01-04 08:00.
    bus_eta::SleepSettings settings;
    settings.enabled = true;
    settings.scheduledWakeEnabled = true;
    settings.scheduledWakeStartMinutes = 8 * 60;
    settings.scheduledWakeEndMinutes = 9 * 60;
    settings.pauseOnHkHolidays = true;

    const unsigned long long delayFromNewYear7am =
        calendar.secondsUntilNextNonHolidayScheduledWake(
            settings, 2027, 1, 1, 5, 7 * 3600);
    // Remaining 17h of Fri + 24h Sat + 24h Sun + 8h Mon = 73h.
    assert(delayFromNewYear7am == 73ULL * 3600ULL);

    // 5-day Easter/Ching Ming break in April 2026: Thu Apr 2 09:00 -> Wed Apr 8 08:00.
    const unsigned long long delayAcrossEaster2026 =
        calendar.secondsUntilNextNonHolidayScheduledWake(
            settings, 2026, 4, 2, 4, 9 * 3600);
    // Remaining 15h Thu + 5 full days (Fri 3, Sat 4, Sun 5, Mon 6, Tue 7) + 8h Wed = 143h.
    assert(delayAcrossEaster2026 == 143ULL * 3600ULL);

    // Normal working day before scheduled wake start wakes today.
    const unsigned long long delayWorkingDay =
        calendar.secondsUntilNextNonHolidayScheduledWake(
            settings, 2027, 1, 4, 1, 7 * 3600 + 30 * 60);
    assert(delayWorkingDay == 30ULL * 60ULL);

    // With holiday pause disabled, scheduled wake behaves identically to daily schedule.
    settings.pauseOnHkHolidays = false;
    assert(calendar.secondsUntilNextNonHolidayScheduledWake(
               settings, 2027, 1, 1, 5, 7 * 3600) == 3600ULL);

    // Periodic sleep maintenance skips weekend completely -> Mon 00:00.
    bus_eta::SleepSettings maintSettings;
    maintSettings.enabled = true;
    maintSettings.scheduledWakeEnabled = false;
    maintSettings.maintenanceHours = 12;
    maintSettings.pauseOnHkHolidays = true;

    // Friday 2027-01-08 18:00 + 12h = Sat 06:00 (weekend) -> Mon 2027-01-11 00:00 (54h).
    const unsigned long long maintOverWeekend =
        calendar.secondsUntilNextNonHolidayMaintenance(
            maintSettings, 2027, 1, 8, 5, 18 * 3600);
    assert(maintOverWeekend == 54ULL * 3600ULL);

    // Normal Tuesday 2027-01-05 08:00 + 12h = Tue 20:00 (working day) -> 12h.
    const unsigned long long maintWorkingDay =
        calendar.secondsUntilNextNonHolidayMaintenance(
            maintSettings, 2027, 1, 5, 2, 8 * 3600);
    assert(maintWorkingDay == 12ULL * 3600ULL);

    // 1823 jCal JSON parsing (with UTF-8 BOM) adds future 2028 dates.
    assert(calendar.needsSync(1800000000));
    const std::string sample1823Json =
        "\xEF\xBB\xBF"
        R"({"vcalendar":[{"vevent":[)"
        R"({"dtstart":["20280101",{"value":"DATE"}],"summary":"The first day of January"},)"
        R"({"dtstart":["20280126",{"value":"DATE"}],"summary":"Lunar New Year's Day"},)"
        R"({"dtstart":["20280127",{"value":"DATE"}],"summary":"The second day of Lunar New Year"},)"
        R"({"dtstart":["20280128",{"value":"DATE"}],"summary":"The third day of Lunar New Year"},)"
        R"({"dtstart":["20280404",{"value":"DATE"}],"summary":"Ching Ming Festival"},)"
        R"({"dtstart":["20280414",{"value":"DATE"}],"summary":"Good Friday"},)"
        R"({"dtstart":["20280415",{"value":"DATE"}],"summary":"The day following Good Friday"},)"
        R"({"dtstart":["20280417",{"value":"DATE"}],"summary":"Easter Monday"},)"
        R"({"dtstart":["20280501",{"value":"DATE"}],"summary":"Labour Day"},)"
        R"({"dtstart":["20280502",{"value":"DATE"}],"summary":"The Birthday of the Buddha"},)"
        R"({"dtstart":["20280501",{"value":"DATE"}],"summary":"Duplicate date test"})"
        R"(]}]})";
    assert(calendar.loadFrom1823Json(sample1823Json, 1800000000));
    assert(calendar.syncedDateCount() == 10);
    assert(calendar.lastSyncedEpoch() == 1800000000);
    assert(calendar.isPublicHoliday(20280126));
    assert(!calendar.needsSync(1800000000 + 86400));
    assert(calendar.needsSync(1800000000 + transitink::kDefaultHolidaySyncIntervalSeconds));

    // Malformed payload fails closed without clearing existing synced dates.
    assert(!calendar.loadFrom1823Json(R"({"invalid":true})", 1800001000));
    assert(calendar.syncedDateCount() == 10);
    assert(calendar.isPublicHoliday(20280126));

    // Cache serialize + reload round-trip.
    const std::string cacheText = calendar.serializeCache();
    transitink::HkHolidayCalendar reloaded;
    assert(reloaded.loadCache(cacheText));
    assert(reloaded.syncedDateCount() == 10);
    assert(reloaded.lastSyncedEpoch() == 1800000000);
    assert(reloaded.isPublicHoliday(20280126));
    assert(!reloaded.loadCache("corrupt\ndata"));
    assert(reloaded.syncedDateCount() == 10);

    return 0;
}
