#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/BusEtaCore.h"

namespace transitink {

constexpr uint32_t kDefaultHolidaySyncIntervalSeconds = 30U * 24U * 60U * 60U;

bool isValidCalendarDate(int year, int month, int day);
uint32_t makeYyyymmdd(int year, int month, int day);
void advanceCalendarDate(int& year, int& month, int& day, int& weekday,
                         unsigned int days);

class HkHolidayCalendar {
public:
    static bool isWeekend(int weekday);

    bool isPublicHoliday(uint32_t yyyymmdd) const;
    bool isHolidayOrWeekend(int year, int month, int day, int weekday) const;
    bool isAutoUpdatePaused(bool pauseOnHkHolidays, int year, int month,
                            int day, int weekday) const;

    bool loadFrom1823Json(const std::string& json, int64_t syncedEpoch);
    bool loadCache(const std::string& cacheText);
    std::string serializeCache() const;

    bool needsSync(int64_t nowEpoch,
                   uint32_t maxAgeSeconds = kDefaultHolidaySyncIntervalSeconds) const;
    int64_t lastSyncedEpoch() const;
    std::size_t syncedDateCount() const;

    unsigned long long secondsUntilNextNonHolidayScheduledWake(
        const bus_eta::SleepSettings& settings,
        int year, int month, int day, int weekday,
        unsigned int secondOfDay) const;

    unsigned long long secondsUntilNextNonHolidayMaintenance(
        const bus_eta::SleepSettings& settings,
        int year, int month, int day, int weekday,
        unsigned int secondOfDay) const;

private:
    std::vector<uint32_t> syncedDates_{};
    int64_t lastSyncedEpoch_ = 0;
};

}  // namespace transitink
