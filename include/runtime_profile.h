#pragma once

#include <Arduino.h>

// -----------------------------------------------------------------------------
// runtime_profile.h
//
// Описывает два runtime-профиля системы:
//   - NORMAL: штатная router-based работа с короткими сообщениями;
//   - OTA:    минимальный runtime с максимальным высвобождением памяти.
//
// Задача файла:
//   - зафиксировать состав профиля;
//   - зафиксировать ожидаемые размеры сообщений и буферов;
//   - не допустить размазывания этих правил по разным модулям.
// -----------------------------------------------------------------------------

namespace app {

enum class RuntimeMode : uint8_t {
    Normal = 0,
    Ota = 1
};

struct RuntimeProfile {
    RuntimeMode mode;
    size_t messageMaxSizeBytes;
    size_t transportRxBufferBytes;
    size_t transportTxBufferBytes;
    bool enableRouter;
    bool enableOtaEngine;
};

RuntimeProfile makeNormalProfile();
RuntimeProfile makeOtaProfile(size_t largestAvailableBlockBytes);
const char* runtimeModeToString(RuntimeMode mode);

}  // namespace app

