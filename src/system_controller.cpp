// -----------------------------------------------------------------------------
// system_controller.cpp
//
// Реализует централизованное переключение runtime-профилей.
//
// Что намеренно закреплено:
//   - только контроллер переключает режимы;
//   - при входе в OTA normal execution layer полностью выключается;
//   - если ресурсов под OTA недостаточно, система выбирает reboot;
//   - после OTA восстановление normal-runtime в текущем запуске не делается.
// -----------------------------------------------------------------------------

#include "system_controller.h"
#include "debug_log.h"

namespace app {

SystemController::SystemController(ResourceManager& resourceManager,
                                   TransportManager& transportManager,
                                   MessageFramer& messageFramer,
                                   RouterRuntime& routerRuntime,
                                   OtaEngine& otaEngine)
    : resourceManager_(resourceManager),
      transportManager_(transportManager),
      messageFramer_(messageFramer),
      routerRuntime_(routerRuntime),
      otaEngine_(otaEngine) {
}

bool SystemController::startNormal(size_t freeHeapBytes, size_t largestBlockBytes) {
    const RuntimeProfile profile = makeNormalProfile();
    DBG_LINE("mode: normal");

    if (!resourceManager_.canStartProfile(profile, freeHeapBytes, largestBlockBytes)) {
        requestReboot("normal_profile_resources_insufficient");
        return false;
    }

    const BufferPlan bufferPlan =
        resourceManager_.buildBufferPlan(profile, freeHeapBytes, largestBlockBytes);

    if (!configureSharedModules(profile, bufferPlan)) {
        requestReboot("normal_shared_modules_config_failed");
        return false;
    }

    if (!routerRuntime_.configure(profile, messageFramer_.outputBuffer()) ||
        !routerRuntime_.start()) {
        requestReboot("router_runtime_start_failed");
        return false;
    }

    currentMode_ = RuntimeMode::Normal;
    bootstrapped_ = true;
    return true;
}

bool SystemController::switchToOta(size_t freeHeapBytes, size_t largestBlockBytes) {
    DBG_LINE("mode: ota");
    stopAllModules();

    const RuntimeProfile profile = makeOtaProfile(largestBlockBytes);
    if (!resourceManager_.canStartProfile(profile, freeHeapBytes, largestBlockBytes)) {
        requestReboot("ota_profile_resources_insufficient");
        return false;
    }

    const BufferPlan bufferPlan =
        resourceManager_.buildBufferPlan(profile, freeHeapBytes, largestBlockBytes);

    if (!configureSharedModules(profile, bufferPlan)) {
        requestReboot("ota_shared_modules_config_failed");
        return false;
    }

    if (!otaEngine_.configure(profile, messageFramer_.outputBuffer()) ||
        !otaEngine_.start()) {
        requestReboot("ota_engine_start_failed");
        return false;
    }

    // После входа в OTA система становится single-purpose runtime. Обратный
    // переход к normal-runtime в рамках текущего запуска не предусмотрен.
    currentMode_ = RuntimeMode::Ota;
    bootstrapped_ = true;
    return true;
}

void SystemController::tick() {
    if (!bootstrapped_) {
        requestReboot("system_not_bootstrapped");
        return;
    }

    if (!transportManager_.isHealthy()) {
        requestReboot("transport_unhealthy");
        return;
    }

    if (!messageFramer_.isHealthy()) {
        requestReboot("framer_unhealthy");
        return;
    }

    if (currentMode_ == RuntimeMode::Normal) {
        if (!routerRuntime_.isHealthy()) {
            requestReboot("router_unhealthy");
            return;
        }

        if (routerRuntime_.consumeOtaRequest()) {
            DBG_LINE("ctrl:switch_ota");
            switchToOta(ESP.getFreeHeap(), ESP.getMaxAllocHeap());
            return;
        }
    }

    if (currentMode_ == RuntimeMode::Ota && otaEngine_.rebootRequired()) {
        requestReboot(
            otaEngine_.lastTransferSucceeded() ? "ota_completed" : "ota_failed");
        return;
    }

    if (currentMode_ == RuntimeMode::Ota && !otaEngine_.isHealthy()) {
        requestReboot("ota_unhealthy");
    }
}

RuntimeMode SystemController::currentMode() const {
    return currentMode_;
}

bool SystemController::rebootRequested() const {
    return rebootRequested_;
}

const char* SystemController::rebootReason() const {
    return rebootReason_;
}

bool SystemController::configureSharedModules(const RuntimeProfile& profile,
                                              const BufferPlan& bufferPlan) {
    if (!transportManager_.configure(
            profile,
            bufferPlan.transportRxBufferBytes,
            bufferPlan.transportTxBufferBytes)) {
        return false;
    }

    if (!messageFramer_.configure(profile, bufferPlan.framerMessageBufferBytes)) {
        return false;
    }

    if (!transportManager_.start()) {
        return false;
    }

    if (!messageFramer_.bindInput(transportManager_.outputStream())) {
        transportManager_.stop();
        return false;
    }

    if (!messageFramer_.start()) {
        transportManager_.stop();
        return false;
    }

    return true;
}

void SystemController::stopAllModules() {
    routerRuntime_.stop();
    otaEngine_.stop();
    messageFramer_.stop();
    transportManager_.stop();
}

void SystemController::requestReboot(const char* reason) {
    rebootRequested_ = true;
    rebootReason_ = reason;
    DBG_TEXT("reboot:req=", reason);
}

}  // namespace app
