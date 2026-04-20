// -----------------------------------------------------------------------------
// resource_manager.cpp
//
// Реализует простейшую политику оценки ресурсов под runtime-профили.
//
// Принцип:
//   - ResourceManager не хранит буферы;
//   - ResourceManager не знает про transport-детали;
//   - ResourceManager только считает, сколько памяти можно дать модулям.
// -----------------------------------------------------------------------------

#include "resource_manager.h"

namespace app {

BufferPlan ResourceManager::buildBufferPlan(const RuntimeProfile& profile,
                                            size_t freeHeapBytes,
                                            size_t largestBlockBytes) const {
    (void)freeHeapBytes;

    BufferPlan plan;
    plan.transportTxBufferBytes = profile.transportTxBufferBytes;
    plan.framerMessageBufferBytes = profile.messageMaxSizeBytes;

    if (profile.mode == RuntimeMode::Normal) {
        plan.transportRxBufferBytes = profile.transportRxBufferBytes;
        return plan;
    }

    // Для OTA входной буфер транспортного слоя намеренно зависит от реально
    // доступного крупнейшего блока. Это позволяет не резервировать большой
    // буфер в NORMAL и не держать его в памяти постоянно.
    const size_t desiredRx = profile.transportRxBufferBytes;
    const size_t safeLargestBlockPart = largestBlockBytes / 2;
    plan.transportRxBufferBytes = desiredRx;

    if (safeLargestBlockPart > 0 && desiredRx > safeLargestBlockPart) {
        plan.transportRxBufferBytes = safeLargestBlockPart;
    }

    if (plan.transportRxBufferBytes < 4U * 1024U) {
        plan.transportRxBufferBytes = 4U * 1024U;
    }

    return plan;
}

bool ResourceManager::canStartProfile(const RuntimeProfile& profile,
                                      size_t freeHeapBytes,
                                      size_t largestBlockBytes) const {
    const BufferPlan plan = buildBufferPlan(profile, freeHeapBytes, largestBlockBytes);

    // Проверка deliberately консервативная: если под профиль нельзя выделить
    // хотя бы транспортный RX и буфер фреймера с запасом, система должна
    // выбрать reboot, а не пытаться работать в полуживом режиме.
    const size_t minimalRequired =
        plan.transportRxBufferBytes +
        plan.transportTxBufferBytes +
        plan.framerMessageBufferBytes +
        4096U;

    return freeHeapBytes >= minimalRequired && largestBlockBytes >= plan.transportRxBufferBytes;
}

}  // namespace app

