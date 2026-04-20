// -----------------------------------------------------------------------------
// router_runtime.cpp
//
// Первая рабочая реализация normal execution layer.
//
// В текущем шаге модуль делает ровно столько, сколько нужно для живого pipeline:
//   - получает уже собранные текстовые сообщения из MessageFramer;
//   - распознает команду перехода в OTA;
//   - не переключает режим сам, а только выставляет флаг для SystemController.
//
// Это важно архитектурно:
//   - RouterRuntime отвечает за normal execution layer;
//   - решение о переключении режима принимает только SystemController.
// -----------------------------------------------------------------------------

#include "router_runtime.h"
#include <cstring>
#include <new>
#include "debug_log.h"

namespace app {

namespace {

constexpr uint16_t kRouterTaskStack = 4096;
constexpr UBaseType_t kRouterTaskPriority = 2;
constexpr uint32_t kStopWaitMs = 400;

}  // namespace

struct RouterRuntime::RuntimeContext {
    char* messageScratch = nullptr;
};

bool RouterRuntime::configure(const RuntimeProfile& profile, MessageBufferHandle_t inputBuffer) {
    if (running_) {
        stop();
    }

    enabledForCurrentProfile_ = (profile.mode == RuntimeMode::Normal && profile.enableRouter);
    messageBufferBytes_ = profile.messageMaxSizeBytes;
    inputBuffer_ = inputBuffer;
    otaRequestPending_ = false;
    return enabledForCurrentProfile_;
}

bool RouterRuntime::start() {
    if (!enabledForCurrentProfile_ || running_ || !inputBuffer_ || messageBufferBytes_ == 0) {
        return false;
    }

    RuntimeContext* context = new (std::nothrow) RuntimeContext();
    if (!context) {
        DBG_LINE("router:ctx_fail");
        return false;
    }

    context->messageScratch = new (std::nothrow) char[messageBufferBytes_ + 1];
    if (!context->messageScratch) {
        delete context;
        DBG_LINE("router:msg_fail");
        return false;
    }

    context_ = context;
    stopRequested_ = false;

    if (xTaskCreate(
            &RouterRuntime::taskEntry,
            "RouterRt",
            kRouterTaskStack,
            this,
            kRouterTaskPriority,
            &taskHandle_) != pdPASS) {
        cleanupContext();
        DBG_LINE("router:task_fail");
        return false;
    }

    running_ = true;
    DBG_LINE("router:start");
    return true;
}

void RouterRuntime::stop() {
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
    DBG_LINE("router:stop");
}

bool RouterRuntime::isHealthy() const {
    return enabledForCurrentProfile_ && running_ && inputBuffer_ != nullptr &&
           context_ != nullptr && context_->messageScratch != nullptr;
}

bool RouterRuntime::consumeOtaRequest() {
    if (!otaRequestPending_) {
        return false;
    }

    otaRequestPending_ = false;
    return true;
}

void RouterRuntime::taskEntry(void* parameter) {
    RouterRuntime* self = static_cast<RouterRuntime*>(parameter);
    if (self) {
        self->taskLoop();
    }

    vTaskDelete(nullptr);
}

void RouterRuntime::taskLoop() {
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

        if (strcmp(context->messageScratch, "ota") == 0 ||
            strcmp(context->messageScratch, "ota:start") == 0) {
            otaRequestPending_ = true;
            DBG_LINE("router:ota_req");
            continue;
        }

        DBG_TEXT("router:msg=", context->messageScratch);
    }

    taskHandle_ = nullptr;
    running_ = false;
}

void RouterRuntime::cleanupContext() {
    if (!context_) {
        return;
    }

    delete[] context_->messageScratch;
    context_->messageScratch = nullptr;

    delete context_;
    context_ = nullptr;
}

}  // namespace app
