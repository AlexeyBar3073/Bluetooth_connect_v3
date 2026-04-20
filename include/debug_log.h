#pragma once

#include <Arduino.h>

// -----------------------------------------------------------------------------
// debug_log.h
//
// Единый слой макросов для отладочного логирования.
//
// Правила проекта:
//   - логирование существует только в debug-сборке;
//   - в release-сборке логи полностью исчезают;
//   - форматирующие printf/snprintf по возможности не используются;
//   - строка логов собирается комбинацией обычных print/println;
//   - сообщения должны быть короткими, но однозначными.
//
// В этом проекте намеренно нет DBG_PRINTF. Это зафиксированное архитектурное
// решение: лог должен быть простым, предсказуемым и дешевым по памяти.
// -----------------------------------------------------------------------------

#if DEBUG_LOG

    #define DBG_NL() do { Serial.println(); } while (0)

    // Короткая готовая строка-лог.
    #define DBG_LINE(msg_literal) do { \
        Serial.println(F(msg_literal)); \
    } while (0)

    // Пара "префикс + текст".
    #define DBG_TEXT(prefix_literal, text_value) do { \
        Serial.print(F(prefix_literal)); \
        Serial.println(text_value); \
    } while (0)

    // Пара "префикс + числовое значение".
    #define DBG_VALUE(prefix_literal, value_expr) do { \
        Serial.print(F(prefix_literal)); \
        Serial.println(value_expr); \
    } while (0)

    // Сообщение из трех логических частей без форматирующего вывода.
    #define DBG_PAIR(prefix_literal, value_a, middle_literal, value_b) do { \
        Serial.print(F(prefix_literal)); \
        Serial.print(value_a); \
        Serial.print(F(middle_literal)); \
        Serial.println(value_b); \
    } while (0)

    // Низкоуровневые макросы на случай, когда нужно вручную собрать строку
    // несколькими шагами без выделения временного форматированного буфера.
    #define DBG_RAW(value_expr) do { \
        Serial.print(value_expr); \
    } while (0)

    #define DBG_RAWLN(value_expr) do { \
        Serial.println(value_expr); \
    } while (0)

#else

    #define DBG_NL() do {} while (0)
    #define DBG_LINE(msg_literal) do {} while (0)
    #define DBG_TEXT(prefix_literal, text_value) do {} while (0)
    #define DBG_VALUE(prefix_literal, value_expr) do {} while (0)
    #define DBG_PAIR(prefix_literal, value_a, middle_literal, value_b) do {} while (0)
    #define DBG_RAW(value_expr) do {} while (0)
    #define DBG_RAWLN(value_expr) do {} while (0)

#endif

