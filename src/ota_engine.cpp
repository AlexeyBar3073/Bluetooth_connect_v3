// -----------------------------------------------------------------------------
// ota_engine.cpp
//
// Первая рабочая реализация OTA execution layer.
//
// На текущем этапе модуль уже включен в реальный pipeline:
//   - получает сообщения от MessageFramer;
//   - живет только в OTA-профиле;
//   - по командам завершения требует reboot через SystemController.
//
// Это пока не полноценная запись firmware во flash, а рабочий execution-layer,
// через который уже проходит поток OTA-сообщений. Следующий шаг развития —
// замена текстовых команд завершения на реальный OTA writer.
// -----------------------------------------------------------------------------

#include "ota_engine.h"
#include <cstring>
#include <new>
#include "debug_log.h"

namespace app {

namespace {

constexpr uint16_t kOtaTaskStack = 4096;
constexpr UBaseType_t kOtaTaskPriority = 2;
constexpr uint32_t kStopWaitMs = 400;

}  // namespace

struct OtaEngine::RuntimeContext {
    char* messageScratch = nullptr;
    uint32_t observedMessages = 0;
};

bool OtaEngine::configure(const RuntimeProfile& profile, MessageBufferHandle_t inputBuffer) {
    if (running_) {
        stop();
    }

    enabledForCurrentProfile_ = (profile.mode == RuntimeMode::Ota && profile.enableOtaEngine);
    messageBufferBytes_ = profile.messageMaxSizeBytes;
    inputBuffer_ = inputBuffer;
    stopRequested_ = false;
    rebootRequired_ = false;
    lastTransferSucceeded_ = false;
    return enabledForCurrentProfile_;
}

bool OtaEngine::start() {
    if (!enabledForCurrentProfile_ || running_ || !inputBuffer_ || messageBufferBytes_ == 0) {
        return false;
    }

    RuntimeContext* context = new (std::nothrow) RuntimeContext();
    if (!context) {
        DBG_LINE("ota:ctx_fail");
        return false;
    }

    context->messageScratch = new (std::nothrow) char[messageBufferBytes_ + 1];
    if (!context->messageScratch) {
        delete context;
        DBG_LINE("ota:msg_fail");
        return false;
    }

    context_ = context;

    if (xTaskCreate(
            &OtaEngine::taskEntry,
            "OtaEngine",
            kOtaTaskStack,
            this,
            kOtaTaskPriority,
            &taskHandle_) != pdPASS) {
        cleanupContext();
        DBG_LINE("ota:task_fail");
        return false;
    }

    running_ = true;
    DBG_LINE("ota:start");
    return true;
}

void OtaEngine::stop() {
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
    DBG_LINE("ota:stop");
}

bool OtaEngine::isHealthy() const {
    if (rebootRequired_) {
        return true;
    }

    return enabledForCurrentProfile_ && running_ && inputBuffer_ != nullptr &&
           context_ != nullptr && context_->messageScratch != nullptr;
}

void OtaEngine::markTransferFinished(bool success) {
    lastTransferSucceeded_ = success;
    rebootRequired_ = true;
    stopRequested_ = true;
}

bool OtaEngine::rebootRequired() const {
    return rebootRequired_;
}

bool OtaEngine::lastTransferSucceeded() const {
    return lastTransferSucceeded_;
}

void OtaEngine::taskEntry(void* parameter) {
    OtaEngine* self = static_cast<OtaEngine*>(parameter);
    if (self) {
        self->taskLoop();
    }

    vTaskDelete(nullptr);
}

void OtaEngine::taskLoop() {
    RuntimeContext* context = context_;
    if (!context || !context->messageScratch || !inputBuffer_) {
        taskHandle_ = nullptr;
        running_ = false;
        return;
    }

    while (!stopRequested_) {
        const size_t received = xMessageBufferReceive(
            inputBuffer_,
            context->messageScratch,
            messageBufferBytes_ + 1,
            25 / portTICK_PERIOD_MS);

        if (received == 0) {
            continue;
        }

        context->messageScratch[messageBufferBytes_] = '\0';
        context->observedMessages++;

        if (strcmp(context->messageScratch, "ota:end:ok") == 0 ||
            strcmp(context->messageScratch, "ota:ok") == 0 ||
            strcmp(context->messageScratch, "ok") == 0) {
            DBG_LINE("ota:done_ok");
            markTransferFinished(true);
            break;
        }

        if (strcmp(context->messageScratch, "ota:end:fail") == 0 ||
            strcmp(context->messageScratch, "ota:fail") == 0 ||
            strcmp(context->messageScratch, "fail") == 0) {
            DBG_LINE("ota:done_fail");
            markTransferFinished(false);
            break;
        }

        DBG_TEXT("ota:msg=", context->messageScratch);
    }

    taskHandle_ = nullptr;
    running_ = false;
}

void OtaEngine::cleanupContext() {
    if (!context_) {
        return;
    }

    delete[] context_->messageScratch;
    context_->messageScratch = nullptr;

    delete context_;
    context_ = nullptr;
}

}  // namespace app
