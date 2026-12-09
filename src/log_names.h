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

#ifndef NINJA_LOG_NAMES_H_
#define NINJA_LOG_NAMES_H_

// Names of the files Ninja creates or reads by default. DOS file systems only
// hold 8.3 names, so the NINJA_DOS32 build uses its own set.

#include <string>

#ifdef NINJA_DOS32
constexpr const char kBuildLogName[] = "NINJA.LOG";
constexpr const char kDepsLogName[] = "NINJA.DEP";
constexpr const char kDefaultManifest[] = "BUILD.NIN";
#else
constexpr const char kBuildLogName[] = ".ninja_log";
constexpr const char kDepsLogName[] = ".ninja_deps";
constexpr const char kDefaultManifest[] = "build.ninja";
#endif

/// The DOS temporary name used while recompacting \a log_path: the extension
/// .LOG becomes .LRC and .DEP becomes .DRC; any other extension becomes .TMP.
inline std::string DosRecompactTempPath(const std::string& log_path) {
  size_t sep = log_path.find_last_of("\\/:");
  size_t name = sep == std::string::npos ? 0 : sep + 1;
  size_t dot = log_path.find('.', name);
  std::string stem = log_path.substr(0, dot);
  std::string ext = dot == std::string::npos ? "" : log_path.substr(dot + 1);
  for (char& c : ext)
    if (c >= 'a' && c <= 'z')
      c = static_cast<char>(c - 'a' + 'A');
  if (ext == "LOG")
    return stem + ".LRC";
  if (ext == "DEP")
    return stem + ".DRC";
  return stem + ".TMP";
}

/// The temporary file written while recompacting the log at \a log_path.
inline std::string RecompactTempPath(const std::string& log_path) {
#ifdef NINJA_DOS32
  return DosRecompactTempPath(log_path);
#else
  return log_path + ".recompact";
#endif
}

#endif  // NINJA_LOG_NAMES_H_
