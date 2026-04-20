#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/message_buffer.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>
#include "runtime_profile.h"

// -----------------------------------------------------------------------------
// message_framer.h
//
// Назначение модуля:
//   - собирать целые сообщения из байтового потока;
//   - гарантировать лимит размера сообщения;
//   - реализовывать backpressure на уровне целого сообщения;
//   - работать одинаково в NORMAL и OTA, меняя только лимиты.
//
// Важно:
//   - framer не знает, что внутри сообщения: JSON, бинарный chunk или иной
//     протокол верхнего уровня;
//   - при переполнении текущего сообщения политика фиксирована: drop whole
//     message, а не частичное повреждение буфера.
// -----------------------------------------------------------------------------

namespace app {

class MessageFramer {
public:
    bool configure(const RuntimeProfile& profile, size_t messageBufferBytes);
    bool bindInput(StreamBufferHandle_t inputStream);
    bool start();
    void stop();
    bool isHealthy() const;

    RuntimeMode currentMode() const;
    size_t messageBufferBytes() const;
    bool dropsWholeMessageOnOverflow() const;
    MessageBufferHandle_t outputBuffer() const;
    uint32_t droppedMessages() const;

private:
    struct RuntimeContext;

    static void taskEntry(void* parameter);
    void taskLoop();
    void cleanupContext();

    RuntimeMode currentMode_ = RuntimeMode::Normal;
    size_t messageBufferBytes_ = 0;
    bool configured_ = false;
    bool running_ = false;
    volatile bool stopRequested_ = false;
    StreamBufferHandle_t inputStream_ = nullptr;
    TaskHandle_t taskHandle_ = nullptr;
    RuntimeContext* context_ = nullptr;
};

}  // namespace app
