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

#include <functional>
#include <string>

namespace controller {

/**
 * Result of an action, the message is shown to the user and may span
 * multiple lines separated by \n
 */
struct ActionResult {
  bool ok;
  std::string message;
};

/**
 * An action offered by the serial menu and the web interface, placed in the
 * menu tree by its path just like a setting, e.g. "update/install"
 */
struct Action {
  const char* path;
  const char* description;
  // Ask for confirmation before running the action
  bool confirm;
  // Actions requiring an input set a hint for the expected input, an empty
  // input cancels them. Actions without one get an empty input passed.
  const char* input_hint;
  std::function<ActionResult(const std::string& input)> run;
};

}  // namespace controller
