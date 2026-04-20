#pragma once

#include <Arduino.h>

// -----------------------------------------------------------------------------
// app_version.h
//
// Единственный источник истины для версии firmware.
//
// Правило проекта:
//   - номер версии изменяется только здесь;
//   - channel и note изменяются только здесь;
//   - никакой второй копии версии в проекте быть не должно.
// -----------------------------------------------------------------------------

#define APP_VERSION_MAJOR   3
#define APP_VERSION_MINOR   0
#define APP_VERSION_PATCH   0
#define APP_VERSION_CHANNEL "draft"
#define APP_VERSION_NOTE    "v4 runtime skeleton with NORMAL and OTA profiles"
#define APP_VERSION_STRING  "3.0.0"

namespace app {

struct AppVersion {
    uint8_t major;
    uint8_t minor;
    uint16_t patch;
    const char* channel;
    const char* note;
    const char* text;
};

static inline AppVersion getAppVersion() {
    AppVersion version = {
        APP_VERSION_MAJOR,
        APP_VERSION_MINOR,
        APP_VERSION_PATCH,
        APP_VERSION_CHANNEL,
        APP_VERSION_NOTE,
        APP_VERSION_STRING
    };
    return version;
}

}  // namespace app

