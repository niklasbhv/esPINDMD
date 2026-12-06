/**
 *  Copyright 2025 Niklas Meyer
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 */

#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace controller {

/**
 * Mutex the owning task may lock repeatedly, e.g. a function locking it
 * that calls another one locking it as well. It is created on first use,
 * which happens while booting, before the tasks are started.
 */
class RecursiveMutex {
 private:
  SemaphoreHandle_t _handle = nullptr;

 public:
  void lock() {
    if (!_handle) _handle = xSemaphoreCreateRecursiveMutex();
    xSemaphoreTakeRecursive(_handle, portMAX_DELAY);
  }
  void unlock() { xSemaphoreGiveRecursive(_handle); }
};

/**
 * Locks the mutex for the lifetime of the object
 */
class ScopedLock {
 private:
  RecursiveMutex& _mutex;

 public:
  explicit ScopedLock(RecursiveMutex& mutex) : _mutex(mutex) { _mutex.lock(); }
  ~ScopedLock() { _mutex.unlock(); }
  ScopedLock(const ScopedLock&) = delete;
  ScopedLock& operator=(const ScopedLock&) = delete;
};

}  // namespace controller
