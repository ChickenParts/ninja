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

#ifndef NINJA_DOS_COMMAND_H_
#define NINJA_DOS_COMMAND_H_

// Helpers for running build commands through DOS EXEC. They are plain string
// functions so that every platform builds and tests them; only the
// NINJA_DOS32 subprocess backend calls them.

#include <functional>
#include <string>

#include "exit_status.h"

/// The longest command tail DOS EXEC accepts (the PSP tail holds 127 bytes
/// including the terminating carriage return).
constexpr size_t kDosMaxCommandTail = 126;

/// Split \a command into the program (first token, without surrounding double
/// quotes) and the tail (everything after it, including the leading space).
/// Return false for an empty or whitespace-only command.
bool SplitDosCommand(const std::string& command, std::string* program,
                     std::string* tail);

enum class DosLaunch {
  Direct,  ///< Load the program with DOS EXEC.
  Shell,   ///< Run the whole command through %COMSPEC% /C.
  NotFound,  ///< A name with a path or extension that does not exist.
};

/// Find \a program the way COMMAND.COM does. A name containing a drive or
/// directory is used as given; otherwise the current directory and then each
/// entry of \a path_env (separated by ';') are searched. A name without an
/// extension is tried with .COM, .EXE and then .BAT. .COM and .EXE launch
/// directly; anything else goes through the shell. A bare name that is not
/// found (for example a COMMAND.COM built-in such as COPY) also goes through
/// the shell, as does a bare name with an unknown extension ("echo.",
/// "my.tool"), since COMMAND.COM ends a built-in's name at a '.'. A name with
/// a path, or with a .COM, .EXE or .BAT extension, that does not exist is
/// NotFound: COMMAND.COM would only print "Bad command or file name" and
/// might still exit 0. \a resolved receives the path found, or is cleared
/// when nothing matched.
DosLaunch ResolveDosProgram(const std::string& program,
                            const std::string& path_env,
                            const std::function<bool(const std::string&)>& exists,
                            std::string* resolved);

/// Check that \a tail fits in a DOS command tail. On failure \a err receives
/// the message telling the user to use an rspfile.
bool CheckDosTail(const std::string& tail, std::string* err);

/// Map the AX value from DOS "get return code" (AH = termination type,
/// AL = exit code) to a Ninja exit status.
ExitStatus MapDosExecStatus(int ax);

/// Explain a termination type other than a normal exit, or return "".
std::string DosExecStatusMessage(int ax);

#endif  // NINJA_DOS_COMMAND_H_
