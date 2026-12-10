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

#include <set>
#include <string>

#include "log_names.h"
#include "test.h"

namespace {

struct FakeFiles {
  explicit FakeFiles(std::set<std::string> files) : files_(std::move(files)) {}
  std::function<bool(const std::string&)> Exists() const {
    return [this](const std::string& path) { return files_.count(path) != 0; };
  }
  std::set<std::string> files_;
};

}  // namespace

TEST(SplitDosCommand, Basic) {
  std::string program, tail;
  ASSERT_TRUE(SplitDosCommand("clang -c a.c", &program, &tail));
  EXPECT_EQ("clang", program);
  EXPECT_EQ(" -c a.c", tail);
}

TEST(SplitDosCommand, Quoted) {
  std::string program, tail;
  ASSERT_TRUE(SplitDosCommand("\"C:\\X Y\\cc.exe\" @r", &program, &tail));
  EXPECT_EQ("C:\\X Y\\cc.exe", program);
  EXPECT_EQ(" @r", tail);
}

TEST(SplitDosCommand, Empty) {
  std::string program, tail;
  EXPECT_FALSE(SplitDosCommand("   ", &program, &tail));
  EXPECT_FALSE(SplitDosCommand("", &program, &tail));
}

TEST(ResolveDosProgram, PrefersComOverExeOverBat) {
  std::string resolved;
  FakeFiles all({"C:\\T\\CC.EXE", "C:\\T\\CC.BAT", "C:\\T\\CC.COM"});
  EXPECT_EQ(DosLaunch::Direct,
            ResolveDosProgram("cc", "C:\\T", all.Exists(), &resolved));
  EXPECT_EQ("C:\\T\\CC.COM", resolved);

  FakeFiles no_com({"C:\\T\\CC.EXE", "C:\\T\\CC.BAT"});
  EXPECT_EQ(DosLaunch::Direct,
            ResolveDosProgram("cc", "C:\\T", no_com.Exists(), &resolved));
  EXPECT_EQ("C:\\T\\CC.EXE", resolved);

  FakeFiles bat_only({"C:\\T\\CC.BAT"});
  EXPECT_EQ(DosLaunch::Shell,
            ResolveDosProgram("cc", "C:\\T", bat_only.Exists(), &resolved));
  EXPECT_EQ("C:\\T\\CC.BAT", resolved);
}

TEST(ResolveDosProgram, CurrentDirFirst) {
  std::string resolved;
  FakeFiles files({".\\CC.EXE", "C:\\T\\CC.EXE"});
  EXPECT_EQ(DosLaunch::Direct,
            ResolveDosProgram("cc", "C:\\T", files.Exists(), &resolved));
  EXPECT_EQ(".\\CC.EXE", resolved);
}

TEST(ResolveDosProgram, ExplicitPathUsedAsIs) {
  std::string resolved;
  FakeFiles files({"SDK\\CLANG.EXE", "C:\\T\\CLANG.EXE"});
  EXPECT_EQ(DosLaunch::Direct, ResolveDosProgram("SDK\\CLANG.EXE", "C:\\T",
                                                 files.Exists(), &resolved));
  EXPECT_EQ("SDK\\CLANG.EXE", resolved);

  // A path without an extension is probed with .COM, .EXE and .BAT but not
  // searched along PATH.
  EXPECT_EQ(DosLaunch::Direct,
            ResolveDosProgram("SDK\\CLANG", "C:\\T", files.Exists(), &resolved));
  EXPECT_EQ("SDK\\CLANG.EXE", resolved);
}

TEST(ResolveDosProgram, ExtensionIsCaseInsensitive) {
  std::string resolved;
  FakeFiles files({"C:\\T\\RUN.bat"});
  EXPECT_EQ(DosLaunch::Shell,
            ResolveDosProgram("C:\\T\\RUN.bat", "", files.Exists(), &resolved));
  EXPECT_EQ("C:\\T\\RUN.bat", resolved);
}

TEST(ResolveDosProgram, ExplicitMissingIsNotFound) {
  std::string resolved = "stale";
  FakeFiles none({});
  EXPECT_EQ(DosLaunch::NotFound,
            ResolveDosProgram("NOSUCH.EXE", "C:\\T", none.Exists(), &resolved));
  EXPECT_EQ("", resolved);
  EXPECT_EQ(DosLaunch::NotFound,
            ResolveDosProgram("SDK\\CLANG", "C:\\T", none.Exists(), &resolved));
}

TEST(ResolveDosProgram, UnknownGoesToShell) {
  std::string resolved = "stale";
  FakeFiles none({});
  EXPECT_EQ(DosLaunch::Shell,
            ResolveDosProgram("copy", "C:\\T;C:\\U", none.Exists(), &resolved));
  EXPECT_EQ("", resolved);
}

TEST(ResolveDosProgram, BareNameWithUnknownExtensionGoesToShell) {
  std::string resolved = "stale";
  FakeFiles none({});
  // COMMAND.COM ends a built-in's name at a dot, so these are not NotFound.
  EXPECT_EQ(DosLaunch::Shell,
            ResolveDosProgram("my.tool", "C:\\T", none.Exists(), &resolved));
  EXPECT_EQ("", resolved);
  EXPECT_EQ(DosLaunch::Shell,
            ResolveDosProgram("echo.", "C:\\T", none.Exists(), &resolved));
  EXPECT_EQ(DosLaunch::Shell,
            ResolveDosProgram("cd..", "C:\\T", none.Exists(), &resolved));
  // A path, or a known executable extension, that is missing is still NotFound.
  EXPECT_EQ(DosLaunch::NotFound,
            ResolveDosProgram("SDK\\my.tool", "C:\\T", none.Exists(), &resolved));
  EXPECT_EQ(DosLaunch::NotFound,
            ResolveDosProgram("my.tool.exe", "C:\\T", none.Exists(), &resolved));
  EXPECT_EQ(DosLaunch::NotFound,
            ResolveDosProgram("run.bat", "C:\\T", none.Exists(), &resolved));
}

TEST(CheckDosTail, Limit) {
  std::string err;
  EXPECT_TRUE(CheckDosTail(std::string(126, 'x'), &err));
  EXPECT_EQ("", err);
  EXPECT_FALSE(CheckDosTail(std::string(127, 'x'), &err));
  EXPECT_EQ(
      "ninja: command line is 127 characters; DOS allows 126. Use rspfile.",
      err);
}

TEST(MapDosExecStatus, All) {
  EXPECT_EQ(ExitSuccess, MapDosExecStatus(0x0000));
  EXPECT_EQ(ExitFailure, MapDosExecStatus(0x0001));
  EXPECT_EQ(ExitInterrupted, MapDosExecStatus(0x0100));
  EXPECT_EQ(ExitInterrupted, MapDosExecStatus(0x0200));
  EXPECT_EQ(ExitFailure, MapDosExecStatus(0x0300));
}

TEST(DosExecStatusMessage, All) {
  EXPECT_EQ("", DosExecStatusMessage(0x0003));
  EXPECT_EQ("interrupted by Ctrl-C", DosExecStatusMessage(0x0100));
  EXPECT_EQ("ended by a critical error", DosExecStatusMessage(0x0200));
  EXPECT_EQ("stayed resident (TSR); not allowed in a build step",
            DosExecStatusMessage(0x0300));
}

TEST(DosRecompactTempPath, Names) {
  EXPECT_EQ("NINJA.LRC", DosRecompactTempPath("NINJA.LOG"));
  EXPECT_EQ("OUT\\NINJA.DRC", DosRecompactTempPath("OUT\\NINJA.DEP"));
  EXPECT_EQ("out/NINJA.LRC", DosRecompactTempPath("out/NINJA.LOG"));
}

TEST(LogNames, UpstreamDefaults) {
#ifdef NINJA_DOS32
  EXPECT_STREQ("NINJA.LOG", kBuildLogName);
  EXPECT_STREQ("NINJA.DEP", kDepsLogName);
  EXPECT_STREQ("BUILD.NIN", kDefaultManifest);
  EXPECT_EQ("NINJA.LRC", RecompactTempPath("NINJA.LOG"));
#else
  EXPECT_STREQ(".ninja_log", kBuildLogName);
  EXPECT_STREQ(".ninja_deps", kDepsLogName);
  EXPECT_STREQ("build.ninja", kDefaultManifest);
  EXPECT_EQ(".ninja_log.recompact", RecompactTempPath(".ninja_log"));
#endif
}
