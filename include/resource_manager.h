#pragma once

#include <Arduino.h>
#include "runtime_profile.h"

// -----------------------------------------------------------------------------
// resource_manager.h
//
// Назначение модуля:
//   - принимать снимок состояния памяти;
//   - рассчитывать профиль буферов под выбранный runtime;
//   - принимать решение, достаточно ли памяти для входа в OTA.
//
// Модуль специально ничего не знает:
//   - про JSON;
//   - про router;
//   - про прикладные команды;
//   - про transport-реализацию.
//
// Это намеренное ограничение: ResourceManager отвечает только за память.
// -----------------------------------------------------------------------------

namespace app {

struct BufferPlan {
    size_t transportRxBufferBytes;
    size_t transportTxBufferBytes;
    size_t framerMessageBufferBytes;
};

class ResourceManager {
public:
    BufferPlan buildBufferPlan(const RuntimeProfile& profile,
                               size_t freeHeapBytes,
                               size_t largestBlockBytes) const;

    bool canStartProfile(const RuntimeProfile& profile,
                         size_t freeHeapBytes,
                         size_t largestBlockBytes) const;
};

}  // namespace app

