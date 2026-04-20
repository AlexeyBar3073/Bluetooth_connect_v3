#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>
#include "runtime_profile.h"

// -----------------------------------------------------------------------------
// transport_manager.h
//
// Назначение модуля:
//   - управлять транспортом на уровне байтов;
//   - применять buffer-profile под текущий runtime;
//   - запускать и останавливать транспортный слой.
//
// Модуль принципиально НЕ отвечает:
//   - за JSON;
//   - за router;
//   - за разбор команд;
//   - за OTA chunk validation.
//
// В реальной реализации именно этот модуль будет владеть runtime-context
// транспорта и жизненным циклом его буферов. Крупные буферы должны жить здесь
// только в пределах активного runtime-профиля, а не глобально.
// -----------------------------------------------------------------------------

namespace app {

class TransportManager {
public:
    bool configure(const RuntimeProfile& profile,
                   size_t rxBufferBytes,
                   size_t txBufferBytes);

    bool start();
    void stop();
    bool isHealthy() const;

    RuntimeMode currentMode() const;
    size_t rxBufferBytes() const;
    size_t txBufferBytes() const;
    StreamBufferHandle_t outputStream() const;
    uint32_t droppedBytes() const;

private:
    struct RuntimeContext;

    static void taskEntry(void* parameter);
    void taskLoop();
    void cleanupContext();

    RuntimeMode currentMode_ = RuntimeMode::Normal;
    size_t rxBufferBytes_ = 0;
    size_t txBufferBytes_ = 0;
    bool configured_ = false;
    bool running_ = false;
    volatile bool stopRequested_ = false;
    TaskHandle_t taskHandle_ = nullptr;
    RuntimeContext* context_ = nullptr;
};

}  // namespace app

