// -----------------------------------------------------------------------------
// transport_manager.cpp
//
// Первая рабочая реализация байтового transport-слоя.
//
// Что уже делает этот модуль:
//   - поднимает runtime-context только на время активного профиля;
//   - создает поток байтов через StreamBuffer;
//   - читает байты из Bluetooth Classic;
//   - в debug-сборке дополнительно умеет читать байты из Serial,
//     но не обходит pipeline, а направляет их в тот же transport-path;
//   - не знает ничего о JSON, router и OTA-командах.
//
// Что принципиально важно:
//   - большие буферы не живут в глобальной области;
//   - при stop() транспорт освобождает свой runtime-context;
//   - NORMAL и OTA отличаются только конфигурацией профиля, а не отдельной
//     логикой уровня бизнес-сценария.
// -----------------------------------------------------------------------------

#include "transport_manager.h"
#include <BluetoothSerial.h>
#include <new>
#include "debug_log.h"

namespace app {

namespace {

constexpr uint16_t kTransportTaskStack = 4096;
constexpr UBaseType_t kTransportTaskPriority = 2;
constexpr uint32_t kStopWaitMs = 400;

}  // namespace

struct TransportManager::RuntimeContext {
    BluetoothSerial* bluetooth = nullptr;
    StreamBufferHandle_t outputStream = nullptr;
    bool debugConsoleEnabled = false;
    uint32_t droppedBytes = 0;
};

bool TransportManager::configure(const RuntimeProfile& profile,
                                 size_t rxBufferBytes,
                                 size_t txBufferBytes) {
    if (running_) {
        stop();
    }

    currentMode_ = profile.mode;
    rxBufferBytes_ = rxBufferBytes;
    txBufferBytes_ = txBufferBytes;
    configured_ = (rxBufferBytes_ > 0 && txBufferBytes_ > 0);
    return configured_;
}

bool TransportManager::start() {
    if (!configured_ || running_) {
        return false;
    }

    RuntimeContext* context = new (std::nothrow) RuntimeContext();
    if (!context) {
        DBG_LINE("transport:ctx_fail");
        return false;
    }

    context->outputStream = xStreamBufferCreate(rxBufferBytes_, 1);
    if (!context->outputStream) {
        delete context;
        DBG_LINE("transport:buf_fail");
        return false;
    }

#if DEBUG_LOG
    context->debugConsoleEnabled = true;
#else
    context->debugConsoleEnabled = false;
#endif

    context->bluetooth = new (std::nothrow) BluetoothSerial();
    if (!context->bluetooth) {
        vStreamBufferDelete(context->outputStream);
        delete context;
        DBG_LINE("transport:bt_obj_fail");
        return false;
    }

    const char* deviceName =
        (currentMode_ == RuntimeMode::Ota) ? "BKV3 OTA" : "BKV3";

    if (!context->bluetooth->begin(deviceName)) {
        // Если Bluetooth недоступен, а debug-консоль разрешена, pipeline все еще
        // можно отлаживать через тот же transport-path с использованием Serial.
        if (!context->debugConsoleEnabled) {
            delete context->bluetooth;
            vStreamBufferDelete(context->outputStream);
            delete context;
            DBG_LINE("transport:bt_fail");
            return false;
        }

        delete context->bluetooth;
        context->bluetooth = nullptr;
        DBG_LINE("transport:bt_skip");
    } else {
        context->bluetooth->setTimeout(1);
    }

    context_ = context;
    stopRequested_ = false;

    if (xTaskCreate(
            &TransportManager::taskEntry,
            "Transport",
            kTransportTaskStack,
            this,
            kTransportTaskPriority,
            &taskHandle_) != pdPASS) {
        cleanupContext();
        DBG_LINE("transport:task_fail");
        return false;
    }

    running_ = true;
    DBG_TEXT("transport:start=", runtimeModeToString(currentMode_));
    DBG_VALUE("transport:rx=", static_cast<unsigned>(rxBufferBytes_));
    return true;
}

void TransportManager::stop() {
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
    DBG_LINE("transport:stop");
}

bool TransportManager::isHealthy() const {
    return configured_ && running_ && context_ != nullptr && context_->outputStream != nullptr;
}

RuntimeMode TransportManager::currentMode() const {
    return currentMode_;
}

size_t TransportManager::rxBufferBytes() const {
    return rxBufferBytes_;
}

size_t TransportManager::txBufferBytes() const {
    return txBufferBytes_;
}

StreamBufferHandle_t TransportManager::outputStream() const {
    return context_ ? context_->outputStream : nullptr;
}

uint32_t TransportManager::droppedBytes() const {
    return context_ ? context_->droppedBytes : 0;
}

void TransportManager::taskEntry(void* parameter) {
    TransportManager* self = static_cast<TransportManager*>(parameter);
    if (self) {
        self->taskLoop();
    }

    vTaskDelete(nullptr);
}

void TransportManager::taskLoop() {
    RuntimeContext* context = context_;
    if (!context || !context->outputStream) {
        taskHandle_ = nullptr;
        running_ = false;
        return;
    }

    uint8_t chunk[64];

    while (!stopRequested_) {
        bool receivedAnyBytes = false;

        if (context->bluetooth && context->bluetooth->available() > 0) {
            const int availableBytes = context->bluetooth->available();
            const int toRead =
                (availableBytes > static_cast<int>(sizeof(chunk)))
                    ? static_cast<int>(sizeof(chunk))
                    : availableBytes;

            const int readCount = context->bluetooth->readBytes(
                reinterpret_cast<char*>(chunk), toRead);

            if (readCount > 0) {
                const size_t written = xStreamBufferSend(
                    context->outputStream, chunk, static_cast<size_t>(readCount), 0);

                if (written < static_cast<size_t>(readCount)) {
                    context->droppedBytes += static_cast<uint32_t>(readCount - written);
                }

                receivedAnyBytes = true;
            }
        }

#if DEBUG_LOG
        if (context->debugConsoleEnabled && Serial.available() > 0) {
            size_t readCount = 0;
            while (Serial.available() > 0 && readCount < sizeof(chunk)) {
                const int value = Serial.read();
                if (value < 0) {
                    break;
                }

                chunk[readCount++] = static_cast<uint8_t>(value);
            }

            if (readCount > 0) {
                const size_t written =
                    xStreamBufferSend(context->outputStream, chunk, readCount, 0);
                if (written < readCount) {
                    context->droppedBytes += static_cast<uint32_t>(readCount - written);
                }

                receivedAnyBytes = true;
            }
        }
#endif

        if (!receivedAnyBytes) {
            vTaskDelay(2 / portTICK_PERIOD_MS);
        }
    }

    taskHandle_ = nullptr;
    running_ = false;
}

void TransportManager::cleanupContext() {
    if (!context_) {
        return;
    }

    if (context_->bluetooth) {
        context_->bluetooth->end();
        delete context_->bluetooth;
        context_->bluetooth = nullptr;
    }

    if (context_->outputStream) {
        vStreamBufferDelete(context_->outputStream);
        context_->outputStream = nullptr;
    }

    delete context_;
    context_ = nullptr;
}

}  // namespace app
