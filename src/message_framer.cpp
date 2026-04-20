// -----------------------------------------------------------------------------
// message_framer.cpp
//
// Первая рабочая реализация отдельного слоя сборки сообщений.
//
// Роль модуля:
//   - читать поток байтов из TransportManager;
//   - собирать сообщения по разделителю '\n';
//   - гарантировать ограничение максимального размера сообщения;
//   - при переполнении ронять целое сообщение целиком;
//   - передавать готовые сообщения downstream через MessageBuffer.
//
// Что принципиально важно:
//   - фреймер не знает семантики сообщения;
//   - фреймер не знает про router или OTA-команды;
//   - крупный буфер сборки живет только во время работы профиля.
// -----------------------------------------------------------------------------

#include "message_framer.h"
#include <new>
#include "debug_log.h"

namespace app {

namespace {

constexpr uint16_t kFramerTaskStack = 4096;
constexpr UBaseType_t kFramerTaskPriority = 2;
constexpr uint32_t kStopWaitMs = 400;

}  // namespace

struct MessageFramer::RuntimeContext {
    MessageBufferHandle_t outputBuffer = nullptr;
    char* assembleBuffer = nullptr;
    uint32_t droppedMessages = 0;
};

bool MessageFramer::configure(const RuntimeProfile& profile, size_t messageBufferBytes) {
    if (running_) {
        stop();
    }

    currentMode_ = profile.mode;
    messageBufferBytes_ = messageBufferBytes;
    configured_ = (messageBufferBytes_ > 0);
    return configured_;
}

bool MessageFramer::bindInput(StreamBufferHandle_t inputStream) {
    inputStream_ = inputStream;
    return inputStream_ != nullptr;
}

bool MessageFramer::start() {
    if (!configured_ || running_ || !inputStream_) {
        return false;
    }

    RuntimeContext* context = new (std::nothrow) RuntimeContext();
    if (!context) {
        DBG_LINE("framer:ctx_fail");
        return false;
    }

    context->assembleBuffer = new (std::nothrow) char[messageBufferBytes_ + 1];
    if (!context->assembleBuffer) {
        delete context;
        DBG_LINE("framer:msg_fail");
        return false;
    }

    const size_t queueCapacity =
        (currentMode_ == RuntimeMode::Normal)
            ? (messageBufferBytes_ * 4U + 64U)
            : (messageBufferBytes_ * 2U + 64U);

    context->outputBuffer = xMessageBufferCreate(queueCapacity);
    if (!context->outputBuffer) {
        delete[] context->assembleBuffer;
        delete context;
        DBG_LINE("framer:out_fail");
        return false;
    }

    context_ = context;
    stopRequested_ = false;

    if (xTaskCreate(
            &MessageFramer::taskEntry,
            "Framer",
            kFramerTaskStack,
            this,
            kFramerTaskPriority,
            &taskHandle_) != pdPASS) {
        cleanupContext();
        DBG_LINE("framer:task_fail");
        return false;
    }

    running_ = true;
    DBG_TEXT("framer:start=", runtimeModeToString(currentMode_));
    DBG_VALUE("framer:max=", static_cast<unsigned>(messageBufferBytes_));
    return true;
}

void MessageFramer::stop() {
    if (!running_ && !context_) {
        return;
    }

    stopRequested_ = true;

    uint32_t waitedMs = 0;
    while (taskHandle_ != nullptr && waitedMs < kStopWaitMs) {
        vTaskDelay(10 / portTICK_PERIOD_MS);
        waitedMs += 10;
    }

    if (taskHandle_ != nullptr) {
        vTaskDelete(taskHandle_);
        taskHandle_ = nullptr;
    }

    running_ = false;
    cleanupContext();
    DBG_LINE("framer:stop");
}

bool MessageFramer::isHealthy() const {
    return configured_ && running_ && inputStream_ != nullptr &&
           context_ != nullptr && context_->outputBuffer != nullptr;
}

RuntimeMode MessageFramer::currentMode() const {
    return currentMode_;
}

size_t MessageFramer::messageBufferBytes() const {
    return messageBufferBytes_;
}

bool MessageFramer::dropsWholeMessageOnOverflow() const {
    return true;
}

MessageBufferHandle_t MessageFramer::outputBuffer() const {
    return context_ ? context_->outputBuffer : nullptr;
}

uint32_t MessageFramer::droppedMessages() const {
    return context_ ? context_->droppedMessages : 0;
}

void MessageFramer::taskEntry(void* parameter) {
    MessageFramer* self = static_cast<MessageFramer*>(parameter);
    if (self) {
        self->taskLoop();
    }

    vTaskDelete(nullptr);
}

void MessageFramer::taskLoop() {
    RuntimeContext* context = context_;
    if (!context || !context->assembleBuffer || !context->outputBuffer || !inputStream_) {
        taskHandle_ = nullptr;
        running_ = false;
        return;
    }

    size_t currentLength = 0;
    bool droppingCurrentMessage = false;
    uint8_t chunk[64];

    while (!stopRequested_) {
        const size_t received = xStreamBufferReceive(
            inputStream_, chunk, sizeof(chunk), 20 / portTICK_PERIOD_MS);

        if (received == 0) {
            continue;
        }

        for (size_t i = 0; i < received; ++i) {
            const char symbol = static_cast<char>(chunk[i]);

            if (symbol == '\r') {
                continue;
            }

            if (symbol == '\n') {
                if (!droppingCurrentMessage && currentLength > 0) {
                    context->assembleBuffer[currentLength] = '\0';
                    const size_t sent = xMessageBufferSend(
                        context->outputBuffer,
                        context->assembleBuffer,
                        currentLength + 1,
                        0);

                    if (sent == 0) {
                        context->droppedMessages++;
                        DBG_LINE("framer:queue_drop");
                    }
                }

                currentLength = 0;
                droppingCurrentMessage = false;
                continue;
            }

            if (droppingCurrentMessage) {
                continue;
            }

            if (currentLength < messageBufferBytes_) {
                context->assembleBuffer[currentLength++] = symbol;
            } else {
                currentLength = 0;
                droppingCurrentMessage = true;
                context->droppedMessages++;
                DBG_LINE("framer:msg_drop");
            }
        }
    }

    taskHandle_ = nullptr;
    running_ = false;
}

void MessageFramer::cleanupContext() {
    if (!context_) {
        return;
    }

    if (context_->outputBuffer) {
        vMessageBufferDelete(context_->outputBuffer);
        context_->outputBuffer = nullptr;
    }

    delete[] context_->assembleBuffer;
    context_->assembleBuffer = nullptr;

    delete context_;
    context_ = nullptr;
}

}  // namespace app
