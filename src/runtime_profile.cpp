// -----------------------------------------------------------------------------
// runtime_profile.cpp
//
// Реализует два профиля выполнения:
//   - NORMAL: маленькие лимиты сообщений и малые буферы;
//   - OTA:    расширенные лимиты, зависящие от крупнейшего свободного блока.
//
// Важно:
//   - размеры профилей централизованы здесь;
//   - модули не должны "на глаз" выбирать размеры буферов самостоятельно.
// -----------------------------------------------------------------------------

#include "runtime_profile.h"

namespace app {

RuntimeProfile makeNormalProfile() {
    RuntimeProfile profile;
    profile.mode = RuntimeMode::Normal;
    profile.messageMaxSizeBytes = 256;
    profile.transportRxBufferBytes = 1024;
    profile.transportTxBufferBytes = 256;
    profile.enableRouter = true;
    profile.enableOtaEngine = false;
    return profile;
}

RuntimeProfile makeOtaProfile(size_t largestAvailableBlockBytes) {
    RuntimeProfile profile;
    profile.mode = RuntimeMode::Ota;
    profile.enableRouter = false;
    profile.enableOtaEngine = true;

    // В OTA размер входного буфера поднимается ступенчато. Это не жесткая
    // реализация транспорта, а договор архитектуры: большой буфер возможен
    // только в OTA и только после освобождения normal-runtime.
    if (largestAvailableBlockBytes >= 64U * 1024U) {
        profile.transportRxBufferBytes = 16U * 1024U;
    } else {
        profile.transportRxBufferBytes = 8U * 1024U;
    }

    profile.messageMaxSizeBytes = 4U * 1024U;
    profile.transportTxBufferBytes = 512;
    return profile;
}

const char* runtimeModeToString(RuntimeMode mode) {
    switch (mode) {
        case RuntimeMode::Normal:
            return "NORMAL";
        case RuntimeMode::Ota:
            return "OTA";
        default:
            return "UNKNOWN";
    }
}

}  // namespace app

