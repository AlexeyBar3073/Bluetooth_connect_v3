#pragma once

#include <Arduino.h>
#include "message_framer.h"
#include "ota_engine.h"
#include "resource_manager.h"
#include "router_runtime.h"
#include "transport_manager.h"

// -----------------------------------------------------------------------------
// system_controller.h
//
// Главный orchestrator проекта.
//
// Отвечает за:
//   - запуск NORMAL-профиля;
//   - переход NORMAL -> OTA;
//   - остановку ненужных модулей перед OTA;
//   - запрос reboot при любой критической проблеме;
//   - соблюдение главного системного правила: после OTA не требуется
//     восстанавливать normal-runtime в рамках текущего запуска.
//
// Это единственная точка, где разрешено переключать профили.
// Модули не должны самовольно переключать систему между режимами.
// -----------------------------------------------------------------------------

namespace app {

class SystemController {
public:
    SystemController(ResourceManager& resourceManager,
                     TransportManager& transportManager,
                     MessageFramer& messageFramer,
                     RouterRuntime& routerRuntime,
                     OtaEngine& otaEngine);

    bool startNormal(size_t freeHeapBytes, size_t largestBlockBytes);
    bool switchToOta(size_t freeHeapBytes, size_t largestBlockBytes);
    void tick();

    RuntimeMode currentMode() const;
    bool rebootRequested() const;
    const char* rebootReason() const;

private:
    bool configureSharedModules(const RuntimeProfile& profile,
                                const BufferPlan& bufferPlan);
    void stopAllModules();
    void requestReboot(const char* reason);

    ResourceManager& resourceManager_;
    TransportManager& transportManager_;
    MessageFramer& messageFramer_;
    RouterRuntime& routerRuntime_;
    OtaEngine& otaEngine_;

    RuntimeMode currentMode_ = RuntimeMode::Normal;
    bool bootstrapped_ = false;
    bool rebootRequested_ = false;
    const char* rebootReason_ = "not_requested";
};

}  // namespace app

