#pragma once

#include <Arduino.h>
#include <cstdint>

#include "core/HkHolidayCore.h"

class HkHolidayClient {
public:
    bool loadCached(transitink::HkHolidayCalendar& calendar);
    bool syncIfNeeded(transitink::HkHolidayCalendar& calendar,
                      int64_t nowEpoch,
                      String& error);

private:
    bool fetch1823Json(String& body, String& error);
    bool saveCache(const transitink::HkHolidayCalendar& calendar);

    int64_t lastAttemptEpoch_ = 0;
};
