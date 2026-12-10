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

#include "dos_command.h"

#include <vector>

namespace {

bool IsBlank(char c) {
  return c == ' ' || c == '\t';
}

std::string Upper(std::string text) {
  for (char& c : text)
    if (c >= 'a' && c <= 'z')
      c = static_cast<char>(c - 'a' + 'A');
  return text;
}

// The extension of the last path component, upper-cased, or "" if none.
std::string Extension(const std::string& path) {
  size_t sep = path.find_last_of("\\/:");
  size_t name = sep == std::string::npos ? 0 : sep + 1;
  size_t dot = path.find_last_of('.');
  if (dot == std::string::npos || dot < name)
    return "";
  return Upper(path.substr(dot));
}

std::string Join(const std::string& dir, const std::string& name) {
  if (dir.empty())
    return name;
  char last = dir[dir.size() - 1];
  if (last == '\\' || last == '/' || last == ':')
    return dir + name;
  return dir + "\\" + name;
}

}  // namespace

bool SplitDosCommand(const std::string& command, std::string* program,
                     std::string* tail) {
  size_t start = 0;
  while (start < command.size() && IsBlank(command[start]))
    ++start;
  if (start == command.size())
    return false;

  size_t end;
  if (command[start] == '"') {
    size_t close = command.find('"', start + 1);
    if (close == std::string::npos) {
      *program = command.substr(start + 1);
      end = command.size();
    } else {
      *program = command.substr(start + 1, close - start - 1);
      end = close + 1;
    }
  } else {
    end = start;
    while (end < command.size() && !IsBlank(command[end]))
      ++end;
    *program = command.substr(start, end - start);
  }
  *tail = command.substr(end);
  return true;
}

DosLaunch ResolveDosProgram(const std::string& program,
                            const std::string& path_env,
                            const std::function<bool(const std::string&)>& exists,
                            std::string* resolved) {
  bool has_dir = program.find_first_of("\\/:") != std::string::npos;
  bool has_ext = !Extension(program).empty();

  std::vector<std::string> dirs;
  std::string name = program;
  if (has_dir) {
    dirs.push_back("");
  } else {
    name = Upper(program);
    dirs.push_back(".");
    size_t begin = 0;
    while (begin <= path_env.size()) {
      size_t semi = path_env.find(';', begin);
      if (semi == std::string::npos)
        semi = path_env.size();
      if (semi > begin)
        dirs.push_back(path_env.substr(begin, semi - begin));
      begin = semi + 1;
    }
  }

  static const char* const kProbe[] = { ".COM", ".EXE", ".BAT" };
  for (const std::string& dir : dirs) {
    std::string base = Join(dir, name);
    if (has_ext) {
      if (exists(base)) {
        *resolved = base;
        std::string ext = Extension(base);
        return ext == ".COM" || ext == ".EXE" ? DosLaunch::Direct
                                              : DosLaunch::Shell;
      }
      continue;
    }
    for (const char* ext : kProbe) {
      std::string candidate = base + ext;
      if (exists(candidate)) {
        *resolved = candidate;
        return ext == kProbe[2] ? DosLaunch::Shell : DosLaunch::Direct;
      }
    }
  }
  resolved->clear();
  // COMMAND.COM ends an internal command name at a '.', so a bare name such
  // as "echo." or "cd.." or "my.tool" has to be left to the shell. Only a
  // path, or an executable extension that does not exist, is NotFound.
  static const char* const kKnownExt[] = { ".COM", ".EXE", ".BAT" };
  bool known_ext = false;
  for (const char* ext : kKnownExt)
    known_ext = known_ext || Extension(program) == ext;
  return has_dir || known_ext ? DosLaunch::NotFound : DosLaunch::Shell;
}

bool CheckDosTail(const std::string& tail, std::string* err) {
  if (tail.size() <= kDosMaxCommandTail) {
    err->clear();
    return true;
  }
  *err = "ninja: command line is " + std::to_string(tail.size()) +
         " characters; DOS allows " + std::to_string(kDosMaxCommandTail) +
         ". Use rspfile.";
  return false;
}

ExitStatus MapDosExecStatus(int ax) {
  int type = (ax >> 8) & 0xff;
  int code = ax & 0xff;
  if (type == 1 || type == 2)
    return ExitInterrupted;
  if (type == 0 && code == 0)
    return ExitSuccess;
  return ExitFailure;
}

std::string DosExecStatusMessage(int ax) {
  switch ((ax >> 8) & 0xff) {
  case 1:
    return "interrupted by Ctrl-C";
  case 2:
    return "ended by a critical error";
  case 3:
    return "stayed resident (TSR); not allowed in a build step";
  default:
    return "";
  }
}
