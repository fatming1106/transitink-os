#include "HkHolidayClient.h"

#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "TransitTlsTrust.h"

namespace {

constexpr const char* kHk1823HolidaysUrl =
    "https://www.1823.gov.hk/common/ical/en.json";
constexpr const char* kHolidayCachePath = "/hk_holidays.txt";
constexpr const char* kHolidayCacheTempPath = "/hk_holidays.tmp";
constexpr int64_t kHolidayRetryBackoffSeconds = 6LL * 60LL * 60LL;
constexpr int kMaxHolidayResponseBytes = 64 * 1024;

}  // namespace

bool HkHolidayClient::loadCached(transitink::HkHolidayCalendar& calendar) {
    if (!LittleFS.begin(true)) {
        return false;
    }
    if (!LittleFS.exists(kHolidayCachePath)) {
        return false;
    }
    File file = LittleFS.open(kHolidayCachePath, FILE_READ);
    if (!file) {
        return false;
    }
    const String content = file.readString();
    file.close();
    return calendar.loadCache(content.c_str());
}

bool HkHolidayClient::saveCache(const transitink::HkHolidayCalendar& calendar) {
    if (!LittleFS.begin(true)) {
        return false;
    }
    const std::string payload = calendar.serializeCache();
    LittleFS.remove(kHolidayCacheTempPath);
    File file = LittleFS.open(kHolidayCacheTempPath, FILE_WRITE, true);
    if (!file) {
        return false;
    }
    const size_t written =
        file.write(reinterpret_cast<const uint8_t*>(payload.data()),
                   payload.size());
    file.close();
    if (written != payload.size()) {
        LittleFS.remove(kHolidayCacheTempPath);
        return false;
    }
    LittleFS.remove(kHolidayCachePath);
    if (!LittleFS.rename(kHolidayCacheTempPath, kHolidayCachePath)) {
        LittleFS.remove(kHolidayCacheTempPath);
        return false;
    }
    return true;
}

bool HkHolidayClient::fetch1823Json(String& body, String& error) {
    WiFiClientSecure tls;
    transitink::configureVerifiedTls(tls);

    HTTPClient http;
    http.setTimeout(10000);
    http.setReuse(false);
    if (!http.begin(tls, kHk1823HolidaysUrl)) {
        error = "無法建立假期 HTTPS 連線";
        return false;
    }
    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        error = String("假期 HTTP 錯誤: ") + code;
        http.end();
        return false;
    }
    const int contentLength = http.getSize();
    if (contentLength > kMaxHolidayResponseBytes) {
        error = "假期回應內容過大";
        http.end();
        return false;
    }
    body = http.getString();
    http.end();
    if (static_cast<int>(body.length()) > kMaxHolidayResponseBytes) {
        body = "";
        error = "假期回應內容過大";
        return false;
    }
    return true;
}

bool HkHolidayClient::syncIfNeeded(transitink::HkHolidayCalendar& calendar,
                                   int64_t nowEpoch,
                                   String& error) {
    error = "";
    if (nowEpoch <= 0 || !calendar.needsSync(nowEpoch)) {
        return false;
    }
    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }
    if (lastAttemptEpoch_ > 0 && nowEpoch >= lastAttemptEpoch_ &&
        nowEpoch - lastAttemptEpoch_ < kHolidayRetryBackoffSeconds) {
        return false;
    }
    lastAttemptEpoch_ = nowEpoch;

    String body;
    if (!fetch1823Json(body, error)) {
        return false;
    }
    if (!calendar.loadFrom1823Json(body.c_str(), nowEpoch)) {
        error = "假期資料格式無效";
        return false;
    }
    saveCache(calendar);
    return true;
}
