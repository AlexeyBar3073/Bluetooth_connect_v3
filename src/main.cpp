// -----------------------------------------------------------------------------
// main.cpp
//
// Точка входа нового проекта Bluetooth_connect_v3.
//
// Что здесь зафиксировано архитектурно:
//   - версия выводится только из include/app_version.h;
//   - крупные глобальные объекты не создаются;
//   - orchestration выполняет только SystemController;
//   - вход в OTA возможен только через контролируемое переключение профиля;
//   - после OTA никакого ручного восстановления runtime не требуется:
//     итогом всегда является reboot.
//
// В этом каркасе объекты orchestration создаются как function-local static.
// Это сделано осознанно:
//   - они малы по памяти;
//   - это не крупные буферы;
//   - так мы избегаем file-scope глобалей и при этом сохраняем доступность
//     объектов между setup() и loop().
// -----------------------------------------------------------------------------

#include <Arduino.h>
#include <cstring>
#include "app_version.h"
#include "debug_log.h"
#include "system_controller.h"

namespace {

app::SystemController& systemController() {
    static app::ResourceManager resourceManager;
    static app::TransportManager transportManager;
    static app::MessageFramer messageFramer;
    static app::RouterRuntime routerRuntime;
    static app::OtaEngine otaEngine;
    static app::SystemController controller(
        resourceManager,
        transportManager,
        messageFramer,
        routerRuntime,
        otaEngine
    );

    return controller;
}

void printBootBanner() {
    const app::AppVersion version = app::getAppVersion();

    DBG_NL();
    DBG_LINE("boot");
    DBG_TEXT("ver=", version.text);
    DBG_TEXT("chan=", version.channel);
    DBG_TEXT("note=", version.note);
    DBG_VALUE("heap=", static_cast<unsigned>(ESP.getFreeHeap()));
    DBG_VALUE("block=", static_cast<unsigned>(ESP.getMaxAllocHeap()));
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(1000);

    printBootBanner();

    app::SystemController& controller = systemController();
    controller.startNormal(ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
    app::SystemController& controller = systemController();

    controller.tick();

    if (controller.rebootRequested()) {
        DBG_TEXT("reboot=", controller.rebootReason());
        delay(250);
        ESP.restart();
    }

    vTaskDelay(50 / portTICK_PERIOD_MS);
}
