#include "core/HkHolidayCore.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace transitink {
namespace {

constexpr unsigned int kSecondsPerDay = 24U * 60U * 60U;
constexpr unsigned int kMinutesPerDay = 24U * 60U;
constexpr unsigned int kMaxHolidayLookaheadDays = 14U;
constexpr std::size_t kMinSyncedDates = 10U;
constexpr std::size_t kMaxSyncedDates = 256U;

// Gazetted Hong Kong General Holidays (excluding Sundays, which are checked
// dynamically via isWeekend). Source: HKSAR Government / 1823.gov.hk.
constexpr std::array<uint32_t, 51> kBuiltInHkPublicHolidays = {
    // 2025
    20250101U,  // The first day of January
    20250129U,  // Lunar New Year's Day
    20250130U,  // The second day of Lunar New Year
    20250131U,  // The third day of Lunar New Year
    20250404U,  // Ching Ming Festival
    20250418U,  // Good Friday
    20250419U,  // The day following Good Friday
    20250421U,  // Easter Monday
    20250501U,  // Labour Day
    20250505U,  // The Birthday of the Buddha
    20250531U,  // Tuen Ng Festival
    20250701U,  // HKSAR Establishment Day
    20251001U,  // National Day
    20251007U,  // The day following the Chinese Mid-Autumn Festival
    20251029U,  // Chung Yeung Festival
    20251225U,  // Christmas Day
    20251226U,  // The first weekday after Christmas Day
    // 2026
    20260101U,  // The first day of January
    20260217U,  // Lunar New Year's Day
    20260218U,  // The second day of Lunar New Year
    20260219U,  // The third day of Lunar New Year
    20260403U,  // Good Friday
    20260404U,  // The day following Good Friday
    20260406U,  // The day following Ching Ming Festival
    20260407U,  // The day following Easter Monday
    20260501U,  // Labour Day
    20260525U,  // The day following the Birthday of the Buddha
    20260619U,  // Tuen Ng Festival
    20260701U,  // HKSAR Establishment Day
    20260926U,  // The day following the Chinese Mid-Autumn Festival
    20261001U,  // National Day
    20261019U,  // The day following Chung Yeung Festival
    20261225U,  // Christmas Day
    20261226U,  // The first weekday after Christmas Day
    // 2027
    20270101U,  // The first day of January
    20270206U,  // Lunar New Year's Day
    20270208U,  // The third day of Lunar New Year
    20270209U,  // The fourth day of Lunar New Year
    20270326U,  // Good Friday
    20270327U,  // The day following Good Friday
    20270329U,  // Easter Monday
    20270405U,  // Ching Ming Festival
    20270501U,  // Labour Day
    20270513U,  // The Birthday of the Buddha
    20270609U,  // Tuen Ng Festival
    20270701U,  // HKSAR Establishment Day
    20270916U,  // The day following the Chinese Mid-Autumn Festival
    20271001U,  // National Day
    20271008U,  // Chung Yeung Festival
    20271225U,  // Christmas Day
    20271227U,  // The first weekday after Christmas Day
};

bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonth(int year, int month) {
    switch (month) {
        case 1:
        case 3:
        case 5:
        case 7:
        case 8:
        case 10:
        case 12:
            return 31;
        case 4:
        case 6:
        case 9:
        case 11:
            return 30;
        case 2:
            return isLeapYear(year) ? 29 : 28;
        default:
            return 0;
    }
}

bool parseYyyymmddDigits(std::string_view token, uint32_t& outDate) {
    if (token.size() != 8) {
        return false;
    }
    for (char ch : token) {
        if (ch < '0' || ch > '9') {
            return false;
        }
    }
    const int year = (token[0] - '0') * 1000 + (token[1] - '0') * 100 +
                     (token[2] - '0') * 10 + (token[3] - '0');
    const int month = (token[4] - '0') * 10 + (token[5] - '0');
    const int day = (token[6] - '0') * 10 + (token[7] - '0');
    if (year < 2020 || year > 2100 || !isValidCalendarDate(year, month, day)) {
        return false;
    }
    outDate = makeYyyymmdd(year, month, day);
    return outDate != 0;
}

std::string_view stripUtf8Bom(std::string_view input) {
    if (input.size() >= 3 &&
        static_cast<unsigned char>(input[0]) == 0xEF &&
        static_cast<unsigned char>(input[1]) == 0xBB &&
        static_cast<unsigned char>(input[2]) == 0xBF) {
        return input.substr(3);
    }
    return input;
}

void skipWhitespace(std::string_view text, std::size_t& pos) {
    while (pos < text.size() &&
           std::isspace(static_cast<unsigned char>(text[pos])) != 0) {
        ++pos;
    }
}

}  // namespace

bool isValidCalendarDate(int year, int month, int day) {
    if (year < 1970 || year > 9999 || month < 1 || month > 12) {
        return false;
    }
    const int maxDay = daysInMonth(year, month);
    return day >= 1 && day <= maxDay;
}

uint32_t makeYyyymmdd(int year, int month, int day) {
    if (!isValidCalendarDate(year, month, day)) {
        return 0;
    }
    return static_cast<uint32_t>(year) * 10000U +
           static_cast<uint32_t>(month) * 100U +
           static_cast<uint32_t>(day);
}

void advanceCalendarDate(int& year, int& month, int& day, int& weekday,
                         unsigned int days) {
    if (!isValidCalendarDate(year, month, day) || weekday < 0 || weekday > 6) {
        return;
    }
    for (unsigned int i = 0; i < days; ++i) {
        ++day;
        if (day > daysInMonth(year, month)) {
            day = 1;
            ++month;
            if (month > 12) {
                month = 1;
                ++year;
            }
        }
        weekday = (weekday + 1) % 7;
    }
}

bool HkHolidayCalendar::isWeekend(int weekday) {
    return weekday == 0 || weekday == 6;
}

bool HkHolidayCalendar::isPublicHoliday(uint32_t yyyymmdd) const {
    if (yyyymmdd == 0) {
        return false;
    }
    if (std::binary_search(kBuiltInHkPublicHolidays.begin(),
                           kBuiltInHkPublicHolidays.end(), yyyymmdd)) {
        return true;
    }
    return std::binary_search(syncedDates_.begin(), syncedDates_.end(), yyyymmdd);
}

bool HkHolidayCalendar::isHolidayOrWeekend(int year, int month, int day,
                                           int weekday) const {
    if (isWeekend(weekday)) {
        return true;
    }
    const uint32_t yyyymmdd = makeYyyymmdd(year, month, day);
    return isPublicHoliday(yyyymmdd);
}

bool HkHolidayCalendar::isAutoUpdatePaused(bool pauseOnHkHolidays,
                                           int year, int month, int day,
                                           int weekday) const {
    if (!pauseOnHkHolidays) {
        return false;
    }
    return isHolidayOrWeekend(year, month, day, weekday);
}

bool HkHolidayCalendar::loadFrom1823Json(const std::string& json,
                                         int64_t syncedEpoch) {
    const std::string_view content = stripUtf8Bom(json);
    if (content.find("\"vcalendar\"") == std::string_view::npos ||
        content.find("\"vevent\"") == std::string_view::npos) {
        return false;
    }

    std::vector<uint32_t> parsed;
    std::size_t pos = 0;
    const std::string_view key = "\"dtstart\"";
    while (pos < content.size()) {
        const std::size_t found = content.find(key, pos);
        if (found == std::string_view::npos) {
            break;
        }
        pos = found + key.size();
        skipWhitespace(content, pos);
        if (pos >= content.size() || content[pos] != ':') {
            continue;
        }
        ++pos;
        skipWhitespace(content, pos);
        if (pos < content.size() && content[pos] == '[') {
            ++pos;
            skipWhitespace(content, pos);
        }
        if (pos >= content.size() || content[pos] != '"') {
            continue;
        }
        ++pos;
        const std::size_t closeQuote = content.find('"', pos);
        if (closeQuote == std::string_view::npos) {
            break;
        }
        uint32_t date = 0;
        if (parseYyyymmddDigits(content.substr(pos, closeQuote - pos), date)) {
            parsed.push_back(date);
            if (parsed.size() > kMaxSyncedDates) {
                return false;
            }
        }
        pos = closeQuote + 1;
    }

    std::sort(parsed.begin(), parsed.end());
    parsed.erase(std::unique(parsed.begin(), parsed.end()), parsed.end());
    if (parsed.size() < kMinSyncedDates) {
        return false;
    }

    syncedDates_ = std::move(parsed);
    lastSyncedEpoch_ = syncedEpoch > 0 ? syncedEpoch : 0;
    return true;
}

bool HkHolidayCalendar::loadCache(const std::string& cacheText) {
    const std::string_view text = stripUtf8Bom(cacheText);
    std::size_t lineStart = 0;
    std::size_t lineIndex = 0;
    int64_t parsedEpoch = 0;
    std::vector<uint32_t> parsedDates;

    while (lineStart < text.size()) {
        std::size_t lineEnd = text.find('\n', lineStart);
        if (lineEnd == std::string_view::npos) {
            lineEnd = text.size();
        }
        std::string_view line = text.substr(lineStart, lineEnd - lineStart);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        lineStart = lineEnd + 1;

        if (line.empty()) {
            continue;
        }
        if (lineIndex == 0) {
            if (line != "v1") {
                return false;
            }
        } else if (lineIndex == 1) {
            constexpr std::string_view prefix = "synced=";
            if (line.size() <= prefix.size() ||
                line.substr(0, prefix.size()) != prefix) {
                return false;
            }
            const std::string_view numStr = line.substr(prefix.size());
            for (char ch : numStr) {
                if (ch < '0' || ch > '9') {
                    return false;
                }
            }
            parsedEpoch = std::strtoll(std::string(numStr).c_str(), nullptr, 10);
        } else {
            uint32_t date = 0;
            if (!parseYyyymmddDigits(line, date)) {
                return false;
            }
            parsedDates.push_back(date);
            if (parsedDates.size() > kMaxSyncedDates) {
                return false;
            }
        }
        ++lineIndex;
    }

    if (lineIndex < 2) {
        return false;
    }

    std::sort(parsedDates.begin(), parsedDates.end());
    parsedDates.erase(std::unique(parsedDates.begin(), parsedDates.end()),
                      parsedDates.end());
    if (parsedDates.size() < kMinSyncedDates) {
        return false;
    }

    syncedDates_ = std::move(parsedDates);
    lastSyncedEpoch_ = parsedEpoch;
    return true;
}

std::string HkHolidayCalendar::serializeCache() const {
    std::string out = "v1\nsynced=";
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%lld\n",
                  static_cast<long long>(lastSyncedEpoch_));
    out += buffer;
    for (uint32_t date : syncedDates_) {
        std::snprintf(buffer, sizeof(buffer), "%08u\n",
                      static_cast<unsigned int>(date));
        out += buffer;
    }
    return out;
}

bool HkHolidayCalendar::needsSync(int64_t nowEpoch,
                                  uint32_t maxAgeSeconds) const {
    if (nowEpoch <= 0) {
        return false;
    }
    if (lastSyncedEpoch_ <= 0 || nowEpoch < lastSyncedEpoch_) {
        return true;
    }
    return static_cast<uint64_t>(nowEpoch - lastSyncedEpoch_) >=
           static_cast<uint64_t>(maxAgeSeconds);
}

int64_t HkHolidayCalendar::lastSyncedEpoch() const {
    return lastSyncedEpoch_;
}

std::size_t HkHolidayCalendar::syncedDateCount() const {
    return syncedDates_.size();
}

unsigned long long HkHolidayCalendar::secondsUntilNextNonHolidayScheduledWake(
    const bus_eta::SleepSettings& settings,
    int year, int month, int day, int weekday,
    unsigned int secondOfDay) const {
    if (!settings.enabled || !settings.scheduledWakeEnabled ||
        secondOfDay >= kSecondsPerDay ||
        settings.scheduledWakeStartMinutes >= kMinutesPerDay ||
        settings.scheduledWakeEndMinutes >= kMinutesPerDay ||
        settings.scheduledWakeStartMinutes == settings.scheduledWakeEndMinutes ||
        !isValidCalendarDate(year, month, day) || weekday < 0 || weekday > 6) {
        return 0;
    }

    if (!settings.pauseOnHkHolidays) {
        return bus_eta::secondsUntilScheduledWakeStart(settings, secondOfDay);
    }

    const unsigned int startSecond = settings.scheduledWakeStartMinutes * 60U;
    if (startSecond > secondOfDay &&
        !isHolidayOrWeekend(year, month, day, weekday)) {
        return static_cast<unsigned long long>(startSecond - secondOfDay);
    }

    int nextYear = year;
    int nextMonth = month;
    int nextDay = day;
    int nextWeekday = weekday;
    for (unsigned int daysAhead = 1; daysAhead <= kMaxHolidayLookaheadDays;
         ++daysAhead) {
        advanceCalendarDate(nextYear, nextMonth, nextDay, nextWeekday, 1);
        if (!isHolidayOrWeekend(nextYear, nextMonth, nextDay, nextWeekday)) {
            return static_cast<unsigned long long>(daysAhead - 1) * kSecondsPerDay +
                   static_cast<unsigned long long>(kSecondsPerDay - secondOfDay) +
                   static_cast<unsigned long long>(startSecond);
        }
    }
    return bus_eta::secondsUntilScheduledWakeStart(settings, secondOfDay);
}

unsigned long long HkHolidayCalendar::secondsUntilNextNonHolidayMaintenance(
    const bus_eta::SleepSettings& settings,
    int year, int month, int day, int weekday,
    unsigned int secondOfDay) const {
    if (!settings.enabled || settings.scheduledWakeEnabled ||
        settings.maintenanceHours == 0 || secondOfDay >= kSecondsPerDay ||
        !isValidCalendarDate(year, month, day) || weekday < 0 || weekday > 6) {
        return 0;
    }

    const unsigned long long intervalSeconds =
        static_cast<unsigned long long>(settings.maintenanceHours) * 3600ULL;
    if (!settings.pauseOnHkHolidays) {
        return intervalSeconds;
    }

    const unsigned long long totalSeconds =
        static_cast<unsigned long long>(secondOfDay) + intervalSeconds;
    const unsigned int daysOffset =
        static_cast<unsigned int>(totalSeconds / kSecondsPerDay);

    int targetYear = year;
    int targetMonth = month;
    int targetDay = day;
    int targetWeekday = weekday;
    advanceCalendarDate(targetYear, targetMonth, targetDay, targetWeekday,
                        daysOffset);
    if (!isHolidayOrWeekend(targetYear, targetMonth, targetDay, targetWeekday)) {
        return intervalSeconds;
    }

    for (unsigned int extraDays = 1; extraDays <= kMaxHolidayLookaheadDays;
         ++extraDays) {
        advanceCalendarDate(targetYear, targetMonth, targetDay, targetWeekday, 1);
        if (!isHolidayOrWeekend(targetYear, targetMonth, targetDay,
                                targetWeekday)) {
            const unsigned long long totalDaysAhead =
                static_cast<unsigned long long>(daysOffset + extraDays);
            return (totalDaysAhead - 1ULL) * kSecondsPerDay +
                   static_cast<unsigned long long>(kSecondsPerDay - secondOfDay);
        }
    }
    return intervalSeconds;
}

}  // namespace transitink
