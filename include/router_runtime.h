#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/message_buffer.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>
#include "runtime_profile.h"

// -----------------------------------------------------------------------------
// router_runtime.h
//
// Назначение модуля:
//   - представлять normal execution layer;
//   - инкапсулировать router-based взаимодействие;
//   - в будущем владеть Protocol и прикладными normal-модулями.
//
// Ключевое правило:
//   - модуль может работать только в NORMAL;
//   - при переходе в OTA он полностью останавливается и не удерживает память.
// -----------------------------------------------------------------------------

namespace app {

class RouterRuntime {
public:
    bool configure(const RuntimeProfile& profile, MessageBufferHandle_t inputBuffer);
    bool start();
    void stop();
    bool isHealthy() const;
    bool consumeOtaRequest();

private:
    struct RuntimeContext;

    static void taskEntry(void* parameter);
    void taskLoop();
    void cleanupContext();

    bool enabledForCurrentProfile_ = false;
    bool running_ = false;
    volatile bool stopRequested_ = false;
    volatile bool otaRequestPending_ = false;
    size_t messageBufferBytes_ = 0;
    MessageBufferHandle_t inputBuffer_ = nullptr;
    TaskHandle_t taskHandle_ = nullptr;
    RuntimeContext* context_ = nullptr;
};

}  // namespace app
