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

// Subprocess backend for DOS. DOS EXEC runs a child to completion before it
// returns, so SubprocessSet::Add() runs each command synchronously and
// DoWork() only reports what has already finished. The child's stdout and
// stderr go to a temporary file (DOS has no pipes between processes), which
// is read back into the subprocess output.

#include "subprocess.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

#include "dos_command.h"

extern "C" int __llvm_libc_dos_exec_wait(const char* path,
                                         const char* command_tail);

namespace {

/// Run \a program with the DOS command \a tail and wait for it. Return AX
/// from DOS "get return code" (AH = termination type, AL = exit code), or -1
/// with errno set when DOS could not load the program.
///
/// This is the only caller of the dos32 runtime's private EXEC helper; it
/// moves to the public API once the runtime offers one.
int RunDosCommand(const std::string& program, const std::string& tail) {
  return __llvm_libc_dos_exec_wait(program.c_str(), tail.c_str());
}

bool IsFile(const std::string& path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

/// Create an empty capture file in %TEMP% (or %TMP%, or the current
/// directory) and return its descriptor, or -1.
int CreateCaptureFile(std::string* path) {
  const char* dir = getenv("TEMP");
  if (!dir || !*dir)
    dir = getenv("TMP");
  std::string prefix = dir && *dir ? dir : ".";
  char last = prefix[prefix.size() - 1];
  if (last != '\\' && last != '/' && last != ':')
    prefix += '\\';
  static unsigned counter = 0;
  for (int attempt = 0; attempt < 4096; ++attempt) {
    char name[16];
    snprintf(name, sizeof(name), "NJ%06X.TMP",
             (static_cast<unsigned>(getpid()) * 4096u + counter++) & 0xffffffu);
    *path = prefix + name;
    int fd = open(path->c_str(), O_RDWR | O_CREAT | O_EXCL | O_TRUNC | O_BINARY,
                  0666);
    if (fd >= 0 || errno != EEXIST)
      return fd;
  }
  return -1;
}

void AppendFile(const std::string& path, std::string* out) {
  FILE* file = fopen(path.c_str(), "rb");
  if (!file)
    return;
  char chunk[4096];
  size_t len;
  while ((len = fread(chunk, 1, sizeof(chunk), file)) > 0)
    out->append(chunk, len);
  fclose(file);
}

}  // namespace

Subprocess::Subprocess(bool use_console)
    : exit_status_(ExitFailure), done_(false), use_console_(use_console) {}

Subprocess::~Subprocess() {}

bool Subprocess::Start(SubprocessSet*, const std::string& command) {
  Run(command);
  return true;
}

void Subprocess::Run(const std::string& command) {
  done_ = true;
  exit_status_ = ExitFailure;
  if (SubprocessSet::IsInterrupted()) {
    exit_status_ = ExitInterrupted;
    return;
  }

  std::string program, tail;
  if (!SplitDosCommand(command, &program, &tail)) {
    buf_ = "ninja: empty command\n";
    return;
  }

  const char* path_env = getenv("PATH");
  std::string resolved;
  std::string executable;
  switch (ResolveDosProgram(program, path_env ? path_env : "", IsFile,
                            &resolved)) {
  case DosLaunch::Direct:
    executable = resolved;
    break;
  case DosLaunch::Shell: {
    const char* comspec = getenv("COMSPEC");
    executable = comspec && *comspec ? comspec : "C:\\COMMAND.COM";
    size_t start = command.find_first_not_of(" \t");
    tail = " /C " + command.substr(start);
    break;
  }
  case DosLaunch::NotFound:
    buf_ = "ninja: cannot find " + program + "\n";
    return;
  }

  std::string err;
  if (!CheckDosTail(tail, &err)) {
    buf_ = err + "\n";
    return;
  }

  fflush(stdout);
  fflush(stderr);
  std::string capture_path;
  int saved_out = -1, saved_err = -1;
  if (!use_console_) {
    int capture = CreateCaptureFile(&capture_path);
    if (capture < 0) {
      buf_ = std::string("ninja: cannot create a capture file: ") +
             strerror(errno) + "\n";
      return;
    }
    saved_out = dup(1);
    saved_err = dup(2);
    if (saved_out < 0 || saved_err < 0 || dup2(capture, 1) < 0 ||
        dup2(capture, 2) < 0) {
      int saved_errno = errno;
      if (saved_out >= 0) {
        dup2(saved_out, 1);
        close(saved_out);
      }
      if (saved_err >= 0) {
        dup2(saved_err, 2);
        close(saved_err);
      }
      close(capture);
      unlink(capture_path.c_str());
      buf_ = std::string("ninja: cannot redirect output: ") +
             strerror(saved_errno) + "\n";
      return;
    }
    close(capture);
  }

  int ax = RunDosCommand(executable, tail);
  int exec_errno = errno;

  if (!use_console_) {
    dup2(saved_out, 1);
    dup2(saved_err, 2);
    close(saved_out);
    close(saved_err);
    AppendFile(capture_path, &buf_);
    unlink(capture_path.c_str());
  }

  if (ax < 0) {
    buf_ += "ninja: cannot run " + executable + ": " + strerror(exec_errno) +
            "\n";
    return;
  }
  exit_status_ = MapDosExecStatus(ax);
  std::string message = DosExecStatusMessage(ax);
  if (!message.empty())
    buf_ += "ninja: " + executable + " " + message + "\n";
  if (exit_status_ == ExitInterrupted)
    SubprocessSet::interrupted_ = SIGINT;
}

void Subprocess::OnPipeReady() {}

ExitStatus Subprocess::Finish() {
  return exit_status_;
}

bool Subprocess::Done() const {
  return done_;
}

const std::string& Subprocess::GetOutput() const {
  return buf_;
}

volatile sig_atomic_t SubprocessSet::interrupted_;

void SubprocessSet::SetInterruptedFlag(int signum) {
  interrupted_ = signum;
}

SubprocessSet::SubprocessSet() {
  interrupted_ = 0;
  struct sigaction act;
  memset(&act, 0, sizeof(act));
  act.sa_handler = SetInterruptedFlag;
  if (sigaction(SIGINT, &act, &old_int_act_) < 0)
    memset(&old_int_act_, 0, sizeof(old_int_act_));
}

SubprocessSet::~SubprocessSet() {
  Clear();
  sigaction(SIGINT, &old_int_act_, 0);
}

Subprocess* SubprocessSet::Add(const std::string& command, bool use_console) {
  Subprocess* subprocess = new Subprocess(use_console);
  subprocess->Start(this, command);
  running_.push_back(subprocess);
  return subprocess;
}

SubprocessSet::WorkResult SubprocessSet::DoWork() {
  bool finished = false;
  for (std::vector<Subprocess*>::iterator i = running_.begin();
       i != running_.end();) {
    if ((*i)->Done()) {
      finished_.push(*i);
      i = running_.erase(i);
      finished = true;
    } else {
      ++i;
    }
  }
  if (IsInterrupted())
    return WorkResult::Interrupted;
  return finished ? WorkResult::SubprocFinished : WorkResult::NoWork;
}

Subprocess* SubprocessSet::NextFinished() {
  if (finished_.empty())
    return NULL;
  Subprocess* subproc = finished_.front();
  finished_.pop();
  return subproc;
}

void SubprocessSet::Clear() {
  for (std::vector<Subprocess*>::iterator i = running_.begin();
       i != running_.end(); ++i)
    delete *i;
  running_.clear();
}
