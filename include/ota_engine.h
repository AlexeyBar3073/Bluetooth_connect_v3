#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/message_buffer.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>
#include "runtime_profile.h"

// -----------------------------------------------------------------------------
// ota_engine.h
//
// Назначение модуля:
//   - принимать сообщения, относящиеся к OTA pipeline;
//   - валидировать OTA-данные;
//   - записывать прошивку;
//   - по завершении требовать reboot.
//
// Ключевой принцип:
//   - модуль не занимается восстановлением normal-runtime после обновления;
//   - успех OTA -> reboot;
//   - ошибка OTA -> reboot;
//   - "подъем" объектов после OTA в рамках текущего runtime не нужен.
// -----------------------------------------------------------------------------

namespace app {

class OtaEngine {
public:
    bool configure(const RuntimeProfile& profile, MessageBufferHandle_t inputBuffer);
    bool start();
    void stop();
    bool isHealthy() const;

    void markTransferFinished(bool success);
    bool rebootRequired() const;
    bool lastTransferSucceeded() const;

private:
    struct RuntimeContext;

    static void taskEntry(void* parameter);
    void taskLoop();
    void cleanupContext();

    bool enabledForCurrentProfile_ = false;
    bool running_ = false;
    volatile bool stopRequested_ = false;
    volatile bool rebootRequired_ = false;
    volatile bool lastTransferSucceeded_ = false;
    size_t messageBufferBytes_ = 0;
    MessageBufferHandle_t inputBuffer_ = nullptr;
    TaskHandle_t taskHandle_ = nullptr;
    RuntimeContext* context_ = nullptr;
};

}  // namespace app
