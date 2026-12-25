// Copyright 2012 Google Inc. All Rights Reserved.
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

#include "exit_status.h"
#include "subprocess.h"

#include <assert.h>
#include <stdio.h>

#include <algorithm>

#include "util.h"

using namespace std;

void CreateProcessOutputPipe(HANDLE* reader, HANDLE* writer) {
  HANDLE private_writer;
  if (!CreatePipe(reader, &private_writer, NULL, 0))
    Win32Fatal("CreatePipe");
  HANDLE self = GetCurrentProcess();
  if (!DuplicateHandle(self, private_writer, self, writer, 0, TRUE,
                       DUPLICATE_SAME_ACCESS | DUPLICATE_CLOSE_SOURCE))
    Win32Fatal("DuplicateHandle");
}

Subprocess::Subprocess(bool use_console)
#ifdef NINJA_WIN95
    : done_(false),
#else
    : overlapped_(), is_reading_(false),
#endif
      child_(NULL), pipe_(NULL), child_pid_(0), use_console_(use_console) {}

Subprocess::~Subprocess() {
  if (pipe_) {
    if (!CloseHandle(pipe_))
      Win32Fatal("CloseHandle");
  }
  // Reap child if forgotten.
  if (child_)
    Finish();
}

#ifdef NINJA_WIN95
HANDLE Subprocess::SetupPipe() {
  HANDLE writer;
  CreateProcessOutputPipe(&pipe_, &writer);
  return writer;
}
#else
HANDLE Subprocess::SetupPipe(HANDLE ioport) {
  char pipe_name[100];
  snprintf(pipe_name, sizeof(pipe_name),
           "\\\\.\\pipe\\ninja_pid%lu_sp%p", GetCurrentProcessId(), this);

  pipe_ = ::CreateNamedPipeA(pipe_name,
                             PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED,
                             PIPE_TYPE_BYTE,
                             PIPE_UNLIMITED_INSTANCES,
                             0, 0, INFINITE, NULL);
  if (pipe_ == INVALID_HANDLE_VALUE)
    Win32Fatal("CreateNamedPipe");

  if (!CreateIoCompletionPort(pipe_, ioport, (ULONG_PTR)this, 0))
    Win32Fatal("CreateIoCompletionPort");

  memset(&overlapped_, 0, sizeof(overlapped_));
  if (!ConnectNamedPipe(pipe_, &overlapped_) &&
      GetLastError() != ERROR_IO_PENDING) {
    Win32Fatal("ConnectNamedPipe");
  }

  // Get the write end of the pipe as a handle inheritable across processes.
  HANDLE output_write_handle =
      CreateFileA(pipe_name, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
  HANDLE output_write_child;
  if (!DuplicateHandle(GetCurrentProcess(), output_write_handle,
                       GetCurrentProcess(), &output_write_child,
                       0, TRUE, DUPLICATE_SAME_ACCESS)) {
    Win32Fatal("DuplicateHandle");
  }
  CloseHandle(output_write_handle);

  return output_write_child;
}
#endif

bool Subprocess::Start(SubprocessSet* set, const string& command) {
#ifdef NINJA_WIN95
  (void)set;
  HANDLE child_pipe = use_console_ ? NULL : SetupPipe();
#else
  HANDLE child_pipe = SetupPipe(set->ioport_);
#endif

  SECURITY_ATTRIBUTES security_attributes;
  memset(&security_attributes, 0, sizeof(SECURITY_ATTRIBUTES));
  security_attributes.nLength = sizeof(SECURITY_ATTRIBUTES);
  security_attributes.bInheritHandle = TRUE;
  // Must be inheritable so subprocesses can dup to children.
  DWORD nul_share = FILE_SHARE_READ | FILE_SHARE_WRITE;
#ifndef NINJA_WIN95
  nul_share |= FILE_SHARE_DELETE;
#endif
  HANDLE nul = CreateFileA("NUL", GENERIC_READ, nul_share,
                           &security_attributes, OPEN_EXISTING, 0, NULL);
  if (nul == INVALID_HANDLE_VALUE)
    Fatal("couldn't open nul");

  STARTUPINFOA startup_info;
  memset(&startup_info, 0, sizeof(startup_info));
  startup_info.cb = sizeof(STARTUPINFO);
  if (!use_console_) {
    startup_info.dwFlags = STARTF_USESTDHANDLES;
    startup_info.hStdInput = nul;
    startup_info.hStdOutput = child_pipe;
    startup_info.hStdError = child_pipe;
  }
  // The IOCP backend also inherits a pipe in console mode for notification.

  PROCESS_INFORMATION process_info;
  memset(&process_info, 0, sizeof(process_info));

  // Ninja handles ctrl-c, except for subprocesses in console pools.
  DWORD process_flags = use_console_ ? 0 : CREATE_NEW_PROCESS_GROUP;

  // Do not prepend 'cmd /c' on Windows, this breaks command
  // lines greater than 8,191 chars.
  if (!CreateProcessA(NULL, (char*)command.c_str(), NULL, NULL,
                      /* inherit handles */ TRUE, process_flags,
                      NULL, NULL,
                      &startup_info, &process_info)) {
    DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND) {
      // File (program) not found error is treated as a normal build
      // action failure.
      if (child_pipe)
        CloseHandle(child_pipe);
      if (pipe_)
        CloseHandle(pipe_);
      CloseHandle(nul);
      pipe_ = NULL;
#ifdef NINJA_WIN95
      done_ = true;
#endif
      // child_ is already NULL;
      buf_ = "CreateProcess failed: The system cannot find the file "
          "specified.\n";
      return true;
    } else {
      fprintf(stderr, "\nCreateProcess failed. Command attempted:\n\"%s\"\n",
              command.c_str());
      const char* hint = NULL;
      // ERROR_INVALID_PARAMETER means the command line was formatted
      // incorrectly. This can be caused by a command line being too long or
      // leading whitespace in the command. Give extra context for this case.
      if (error == ERROR_INVALID_PARAMETER) {
        if (command.length() > 0 && (command[0] == ' ' || command[0] == '\t'))
          hint = "command contains leading whitespace";
        else
          hint = "is the command line too long?";
      }
      Win32Fatal("CreateProcess", hint);
    }
  }

  // Close pipe channel only used by the child.
  if (child_pipe)
    CloseHandle(child_pipe);
  CloseHandle(nul);

  CloseHandle(process_info.hThread);
  child_ = process_info.hProcess;
  child_pid_ = process_info.dwProcessId;

  return true;
}

#ifdef NINJA_WIN95
bool Subprocess::Poll() {
  DWORD status = WaitForSingleObject(child_, 0);
  if (status == WAIT_FAILED)
    Win32Fatal("WaitForSingleObject");
  done_ = status == WAIT_OBJECT_0;

  if (!pipe_)
    return done_;

  DWORD available = 0;
  if (!PeekNamedPipe(pipe_, NULL, 0, NULL, &available, NULL) &&
      GetLastError() != ERROR_BROKEN_PIPE) {
    Win32Fatal("PeekNamedPipe");
  }

  // Cap the work per running child so noisy jobs cannot starve others.
  // Once the process exits, read all the bytes still in the pipe.
  char buf[4 << 10];
  if (!done_ && available > sizeof(buf))
    available = sizeof(buf);

  while (available) {
    DWORD bytes = 0;
    if (!::ReadFile(pipe_, buf, std::min<DWORD>(available, sizeof(buf)),
                    &bytes, NULL)) {
      if (GetLastError() == ERROR_BROKEN_PIPE)
        break;
      Win32Fatal("ReadFile");
    }
    if (!bytes)
      break;
    buf_.append(buf, bytes);
    available -= bytes;
  }

  if (done_) {
    CloseHandle(pipe_);
    pipe_ = NULL;
  }
  return done_;
}
#else
void Subprocess::OnPipeReady() {
  DWORD bytes;
  if (!GetOverlappedResult(pipe_, &overlapped_, &bytes, TRUE)) {
    if (GetLastError() == ERROR_BROKEN_PIPE) {
      CloseHandle(pipe_);
      pipe_ = NULL;
      return;
    }
    Win32Fatal("GetOverlappedResult");
  }

  if (is_reading_ && bytes)
    buf_.append(overlapped_buf_, bytes);

  memset(&overlapped_, 0, sizeof(overlapped_));
  is_reading_ = true;
  if (!::ReadFile(pipe_, overlapped_buf_, sizeof(overlapped_buf_),
                  &bytes, &overlapped_)) {
    if (GetLastError() == ERROR_BROKEN_PIPE) {
      CloseHandle(pipe_);
      pipe_ = NULL;
      return;
    }
    if (GetLastError() != ERROR_IO_PENDING)
      Win32Fatal("ReadFile");
  }

  // Even if we read any bytes in the readfile call, we'll enter this
  // function again later and get them at that point.
}
#endif

ExitStatus Subprocess::Finish() {
  if (!child_)
    return ExitFailure;

  if (WaitForSingleObject(child_, INFINITE) == WAIT_FAILED)
    Win32Fatal("WaitForSingleObject");

  DWORD exit_code = 0;
  if (!GetExitCodeProcess(child_, &exit_code))
    Win32Fatal("GetExitCodeProcess");

  CloseHandle(child_);
  child_ = NULL;

  return exit_code == CONTROL_C_EXIT ? ExitInterrupted :
                                       static_cast<ExitStatus>(exit_code);
}

bool Subprocess::Done() const {
#ifdef NINJA_WIN95
  return done_;
#else
  return pipe_ == NULL;
#endif
}

const string& Subprocess::GetOutput() const {
  return buf_;
}

#ifdef NINJA_WIN95
HANDLE SubprocessSet::interrupted_event_;
#else
HANDLE SubprocessSet::ioport_;
#endif

SubprocessSet::SubprocessSet() {
#ifdef NINJA_WIN95
  interrupted_event_ = CreateEventA(NULL, FALSE, FALSE, NULL);
  if (!interrupted_event_)
    Win32Fatal("CreateEvent");
#else
  ioport_ = ::CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 1);
  if (!ioport_)
    Win32Fatal("CreateIoCompletionPort");
#endif
  if (!SetConsoleCtrlHandler(NotifyInterrupted, TRUE))
    Win32Fatal("SetConsoleCtrlHandler");
}

SubprocessSet::~SubprocessSet() {
  Clear();

  SetConsoleCtrlHandler(NotifyInterrupted, FALSE);
#ifdef NINJA_WIN95
  CloseHandle(interrupted_event_);
#else
  CloseHandle(ioport_);
#endif
}

BOOL WINAPI SubprocessSet::NotifyInterrupted(DWORD dwCtrlType) {
  if (dwCtrlType == CTRL_C_EVENT || dwCtrlType == CTRL_BREAK_EVENT) {
#ifdef NINJA_WIN95
    if (!SetEvent(interrupted_event_))
      Win32Fatal("SetEvent");
#else
    if (!PostQueuedCompletionStatus(ioport_, 0, 0, NULL))
      Win32Fatal("PostQueuedCompletionStatus");
#endif
    return TRUE;
  }

  return FALSE;
}

Subprocess *SubprocessSet::Add(const string& command, bool use_console) {
  Subprocess *subprocess = new Subprocess(use_console);
  if (!subprocess->Start(this, command)) {
    delete subprocess;
    return 0;
  }
  if (subprocess->child_)
    running_.push_back(subprocess);
  else
    finished_.push(subprocess);
  return subprocess;
}

SubprocessSet::WorkResult SubprocessSet::DoWork() {
#ifdef NINJA_WIN95
  // Only process and event handles are waitable. Check every process on
  // each pass, including jobs beyond the wait API's handle limit.
  HANDLE waits[MAXIMUM_WAIT_OBJECTS];
  DWORD count = 1;
  waits[0] = interrupted_event_;
  DWORD status = WaitForSingleObject(interrupted_event_, 0);
  if (status == WAIT_FAILED)
    Win32Fatal("WaitForSingleObject");
  if (status == WAIT_OBJECT_0)
    return WorkResult::Interrupted;

  auto next_running = running_.begin();
  WorkResult result = WorkResult::NoWork;
  for (Subprocess* subproc : running_) {
    if (subproc->Poll()) {
      finished_.push(subproc);
      result = WorkResult::SubprocFinished;
    } else {
      *next_running++ = subproc;
      if (count < MAXIMUM_WAIT_OBJECTS)
        waits[count++] = subproc->child_;
    }
  }
  running_.erase(next_running, running_.end());
  if (result != WorkResult::NoWork || running_.empty())
    return result;

  // Wake periodically to drain output from children that are still running.
  status = WaitForMultipleObjects(count, waits, FALSE, 10);
  if (status == WAIT_FAILED)
    Win32Fatal("WaitForMultipleObjects");
  return status == WAIT_OBJECT_0 ? WorkResult::Interrupted : result;
#else
  DWORD bytes_read;
  Subprocess* subproc;
  OVERLAPPED* overlapped;
  WorkResult work_result = WorkResult::NoWork;

  if (!GetQueuedCompletionStatus(ioport_, &bytes_read, (PULONG_PTR)&subproc,
                                 &overlapped, INFINITE)) {
    if (GetLastError() != ERROR_BROKEN_PIPE)
      Win32Fatal("GetQueuedCompletionStatus");
  }

  if (!subproc) // A NULL subproc indicates that we were interrupted and is
                // delivered by NotifyInterrupted above.
    return WorkResult::Interrupted;

  subproc->OnPipeReady();

  if (subproc->Done()) {
    vector<Subprocess*>::iterator end =
        remove(running_.begin(), running_.end(), subproc);
    if (running_.end() != end) {
      finished_.push(subproc);
      running_.resize(end - running_.begin());
      work_result = WorkResult::SubprocFinished;
    }
  }

  return work_result;
#endif
}

Subprocess* SubprocessSet::NextFinished() {
  if (finished_.empty())
    return NULL;
  Subprocess* subproc = finished_.front();
  finished_.pop();
  return subproc;
}

void SubprocessSet::Clear() {
  for (vector<Subprocess*>::iterator i = running_.begin();
       i != running_.end(); ++i) {
    // Since the foreground process is in our process group, it will receive a
    // CTRL_C_EVENT or CTRL_BREAK_EVENT at the same time as us.
    Subprocess* subproc = *i;
    if (!subproc->child_ || subproc->use_console_)
      continue;
    if (WaitForSingleObject(subproc->child_, 0) == WAIT_OBJECT_0)
      continue;
    if (!GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, subproc->child_pid_))
      Win32Fatal("GenerateConsoleCtrlEvent");
  }
  for (vector<Subprocess*>::iterator i = running_.begin();
       i != running_.end(); ++i)
    delete *i;
  running_.clear();
}
