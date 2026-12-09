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

// Tests for the synchronous DOS EXEC backend (subprocess-dos32.cc). They run
// in a DOS guest with DOSCHILD.EXE in the current directory or on PATH.

#include "subprocess.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

#include "exit_status.h"
#include "test.h"

namespace {

struct SubprocessDos32 : public testing::Test {
  SubprocessSet subprocs_;

  // Add \a command and run it; the DOS backend finishes it inside Add().
  Subprocess* Run(const std::string& command, bool use_console = false) {
    Subprocess* subproc = subprocs_.Add(command, use_console);
    EXPECT_NE(static_cast<Subprocess*>(nullptr), subproc);
    if (!subproc)
      return nullptr;
    while (!subproc->Done())
      subprocs_.DoWork();
    return subproc;
  }
};

}  // namespace

TEST_F(SubprocessDos32, EchoCaptured) {
  Subprocess* subproc = Run("ECHO hi");
  ASSERT_NE(static_cast<Subprocess*>(nullptr), subproc);
  EXPECT_EQ(ExitSuccess, subproc->Finish());
  EXPECT_EQ("hi\r\n", subproc->GetOutput());
}

TEST_F(SubprocessDos32, ExitCodeFailure) {
  Subprocess* subproc = Run("DOSCHILD.EXE exit 3");
  ASSERT_NE(static_cast<Subprocess*>(nullptr), subproc);
  EXPECT_EQ(ExitFailure, subproc->Finish());
}

TEST_F(SubprocessDos32, ExitCodeSuccess) {
  Subprocess* subproc = Run("DOSCHILD exit 0");
  ASSERT_NE(static_cast<Subprocess*>(nullptr), subproc);
  EXPECT_EQ(ExitSuccess, subproc->Finish());
  EXPECT_EQ("", subproc->GetOutput());
}

TEST_F(SubprocessDos32, StderrCaptured) {
  Subprocess* subproc = Run("DOSCHILD.EXE err boom");
  ASSERT_NE(static_cast<Subprocess*>(nullptr), subproc);
  EXPECT_EQ(ExitFailure, subproc->Finish());
  EXPECT_EQ("boom", subproc->GetOutput());
}

TEST_F(SubprocessDos32, MissingProgram) {
  Subprocess* subproc = Run("NOSUCH.EXE -c a.c");
  ASSERT_NE(static_cast<Subprocess*>(nullptr), subproc);
  EXPECT_EQ(ExitFailure, subproc->Finish());
  EXPECT_NE(std::string::npos, subproc->GetOutput().find("NOSUCH.EXE"));
}

TEST_F(SubprocessDos32, LargeOutputCaptured) {
  Subprocess* subproc = Run("DOSCHILD.EXE out 307200");
  ASSERT_NE(static_cast<Subprocess*>(nullptr), subproc);
  EXPECT_EQ(ExitSuccess, subproc->Finish());
  const std::string& out = subproc->GetOutput();
  ASSERT_EQ(307200u, out.size());
  EXPECT_EQ('a', out[0]);
  EXPECT_EQ(static_cast<char>('a' + 307199 % 26), out[307199]);
}

TEST_F(SubprocessDos32, HandlesRestoredAfterFailure) {
  struct stat before_out, before_err, after_out, after_err;
  ASSERT_EQ(0, fstat(1, &before_out));
  ASSERT_EQ(0, fstat(2, &before_err));
  Subprocess* subproc = Run("DOSCHILD.EXE err boom");
  ASSERT_NE(static_cast<Subprocess*>(nullptr), subproc);
  EXPECT_EQ(ExitFailure, subproc->Finish());
  ASSERT_EQ(0, fstat(1, &after_out));
  ASSERT_EQ(0, fstat(2, &after_err));
  // Had the capture file stayed on handle 1 or 2, its mode or size would
  // differ from the handle the test started with.
  EXPECT_EQ(before_out.st_mode, after_out.st_mode);
  EXPECT_EQ(before_out.st_size, after_out.st_size);
  EXPECT_EQ(before_err.st_mode, after_err.st_mode);
  EXPECT_EQ(before_err.st_size, after_err.st_size);
}

TEST_F(SubprocessDos32, TailTooLong) {
  unlink("MARK.TMP");
  std::string command = "DOSCHILD.EXE touch MARK.TMP ";
  // The tail starts at the space after the program name.
  std::string tail = command.substr(strlen("DOSCHILD.EXE"));
  command += std::string(127 - tail.size(), 'x');
  Subprocess* subproc = Run(command);
  ASSERT_NE(static_cast<Subprocess*>(nullptr), subproc);
  EXPECT_EQ(ExitFailure, subproc->Finish());
  EXPECT_NE(std::string::npos,
            subproc->GetOutput().find(
                "ninja: command line is 127 characters; DOS allows 126. "
                "Use rspfile."));
  struct stat st;
  EXPECT_NE(0, stat("MARK.TMP", &st));
}

TEST_F(SubprocessDos32, ConsoleNotCaptured) {
  Subprocess* subproc = Run("DOSCHILD.EXE out 5", true);
  ASSERT_NE(static_cast<Subprocess*>(nullptr), subproc);
  EXPECT_EQ(ExitSuccess, subproc->Finish());
  EXPECT_EQ("", subproc->GetOutput());
}

TEST_F(SubprocessDos32, SetRunsInOrder) {
  Subprocess* first = subprocs_.Add("DOSCHILD.EXE out 1");
  Subprocess* second = subprocs_.Add("DOSCHILD.EXE out 2");
  ASSERT_NE(static_cast<Subprocess*>(nullptr), first);
  ASSERT_NE(static_cast<Subprocess*>(nullptr), second);
  while (!subprocs_.running_.empty())
    subprocs_.DoWork();
  ASSERT_EQ(first, subprocs_.NextFinished());
  ASSERT_EQ(second, subprocs_.NextFinished());
  EXPECT_EQ("a", first->GetOutput());
  EXPECT_EQ("ab", second->GetOutput());
  delete first;
  delete second;
}
