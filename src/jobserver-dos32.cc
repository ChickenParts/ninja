// Copyright 2026 ChickenParts contributors. All Rights Reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "jobserver.h"

// DOS runs one command at a time, so there is no jobserver to join.
std::unique_ptr<Jobserver::Client> Jobserver::Client::Create(
    const Jobserver::Config& config, std::string* error) {
  // The same answer as the other platforms when no jobserver was requested.
  if (config.mode == Jobserver::Config::kModeNone)
    *error = "Unsupported jobserver mode";
  else
    *error = "the jobserver is not available on DOS";
  return nullptr;
}
