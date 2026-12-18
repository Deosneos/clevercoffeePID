/**
 * @file StateLock.h
 *
 * @brief Serialises access to shared machine state between FreeRTOS tasks
 *
 * The Arduino loop task and the AsyncTCP task (which runs all web server
 * handlers) both read and modify the same state: the config JSON document,
 * the parameter registry, global machine variables, the MQTT client, the
 * display and the logger. None of these are thread-safe.
 *
 * loop() holds this lock for the duration of each iteration. Web handlers
 * acquire it (with a timeout) before touching any shared state, so they run
 * between loop iterations instead of in the middle of one.
 *
 * The mutex is recursive so code paths that are reachable from both a locked
 * caller and a locking callee do not deadlock.
 */

#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

class StateLock {
    public:
        /**
         * @brief Create the mutex. Call once early in setup(), before any other task can use it.
         */
        static void init() {
            if (_handle == nullptr) {
                _handle = xSemaphoreCreateRecursiveMutex();
            }
        }

        /**
         * @brief Acquire the lock, waiting at most @p timeout ticks
         */
        explicit StateLock(const TickType_t timeout = portMAX_DELAY) :
            _locked(_handle != nullptr && xSemaphoreTakeRecursive(_handle, timeout) == pdTRUE) {
        }

        ~StateLock() {
            if (_locked) {
                xSemaphoreGiveRecursive(_handle);
            }
        }

        StateLock(const StateLock&) = delete;
        StateLock& operator=(const StateLock&) = delete;

        /**
         * @return true if the lock was acquired within the timeout
         */
        [[nodiscard]] bool locked() const {
            return _locked;
        }

    private:
        inline static SemaphoreHandle_t _handle = nullptr;
        bool _locked;
};

/**
 * @brief Maximum time a web handler waits for the main loop before giving up with 503
 */
constexpr TickType_t WEB_STATE_LOCK_TIMEOUT = pdMS_TO_TICKS(3000);

/**
 * @brief Acquire the state lock at the top of a web handler, or answer 503 and return
 */
#define WEB_LOCK_OR_503(request)                                                                                                                                                                       \
    StateLock webStateLock(WEB_STATE_LOCK_TIMEOUT);                                                                                                                                                    \
    if (!webStateLock.locked()) {                                                                                                                                                                      \
        (request)->send(503, "text/plain", "Machine busy, please retry");                                                                                                                              \
        return;                                                                                                                                                                                        \
    }
