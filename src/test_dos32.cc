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

// Test runner for the NINJA_DOS32 build of ninja_test (see test_dos32.h).
// It prints googletest-style result lines so the same tooling can read
// either runner's output.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "getopt.h"
#include "test.h"

namespace {

struct RegisteredTest {
  testing::Test* (*factory)();
  const char* name;
};

// Tests register from static initializers, whose order is unspecified, so
// this cannot be a std::vector: its constructor might run after some
// RegisterTest() calls.
RegisteredTest g_tests[4096];
int g_test_count;

std::string g_failure_note;

void Usage() {
  fprintf(stderr,
          "usage: NINJATST [--gtest_filter=POSITIVE[:POSITIVE...]"
          "[-NEGATIVE[:NEGATIVE...]]]\n"
          "  '*' matches any substring and '?' any one character.\n");
}

bool PatternMatches(const char* pattern, const char* end, const char* str) {
  if (pattern == end)
    return *str == '\0';
  switch (*pattern) {
  case '*':
    return (*str != '\0' && PatternMatches(pattern, end, str + 1)) ||
           PatternMatches(pattern + 1, end, str);
  case '?':
    return *str != '\0' && PatternMatches(pattern + 1, end, str + 1);
  default:
    return *pattern == *str && PatternMatches(pattern + 1, end, str + 1);
  }
}

/// True if \a name matches any ':'-separated pattern in [begin, end).
bool AnyPatternMatches(const char* begin, const char* end, const char* name) {
  while (begin < end) {
    const char* colon = static_cast<const char*>(memchr(begin, ':', end - begin));
    const char* stop = colon ? colon : end;
    if (stop > begin && PatternMatches(begin, stop, name))
      return true;
    begin = stop + 1;
  }
  return false;
}

bool TestMatchesFilter(const char* name, const char* filter) {
  const char* dash = strchr(filter, '-');
  const char* positive_end = dash ? dash : filter + strlen(filter);
  bool positive = positive_end == filter
                      ? true
                      : AnyPatternMatches(filter, positive_end, name);
  bool negative =
      dash && AnyPatternMatches(dash + 1, dash + strlen(dash), name);
  return positive && !negative;
}

}  // namespace

testing::Test* g_current_test;

void RegisterTest(testing::Test* (*factory)(), const char* name) {
  if (g_test_count == static_cast<int>(sizeof(g_tests) / sizeof(g_tests[0]))) {
    fprintf(stderr, "too many tests\n");
    abort();
  }
  g_tests[g_test_count].factory = factory;
  g_tests[g_test_count++].name = name;
}

std::string testing::g_failure_detail;

bool testing::Test::Check(bool condition, const char* file, int line,
                          const char* error) {
  if (!condition) {
    printf("%s:%d: Failure\n%s\n", file, line, error);
    if (!testing::g_failure_detail.empty()) {
      printf("%s\n", testing::g_failure_detail.c_str());
      testing::g_failure_detail.clear();
    }
    fflush(stdout);
    failed_ = true;
  }
  return condition;
}

testing::Message::~Message() {
  if (!text_.empty()) {
    printf("%s\n", text_.c_str());
    fflush(stdout);
  }
}

int main(int argc, char** argv) {
  const char* filter = "*";
  enum { OPT_GTEST_FILTER = 1 };
  const option kLongOptions[] = {
    { "gtest_filter", required_argument, NULL, OPT_GTEST_FILTER },
    { NULL, 0, NULL, 0 }
  };
  int opt;
  while ((opt = getopt_long(argc, argv, "h", kLongOptions, NULL)) != -1) {
    if (opt != OPT_GTEST_FILTER) {
      Usage();
      return 1;
    }
    filter = optarg;
  }

  std::vector<int> selected;
  for (int i = 0; i < g_test_count; ++i)
    if (TestMatchesFilter(g_tests[i].name, filter))
      selected.push_back(i);

  printf("[==========] Running %d tests.\n", static_cast<int>(selected.size()));
  std::vector<const char*> failed;
  for (int index : selected) {
    printf("[ RUN      ] %s\n", g_tests[index].name);
    fflush(stdout);
    testing::Test* test = g_tests[index].factory();
    test->SetUp();
    test->TestBody();
    test->TearDown();
    bool ok = !test->Failed();
    delete test;
    printf("[ %s ] %s\n", ok ? "      OK" : " FAILED ", g_tests[index].name);
    fflush(stdout);
    if (!ok)
      failed.push_back(g_tests[index].name);
  }

  printf("[==========] %d tests ran.\n", static_cast<int>(selected.size()));
  printf("[  PASSED  ] %d tests.\n",
         static_cast<int>(selected.size() - failed.size()));
  if (!failed.empty()) {
    printf("[  FAILED  ] %d tests, listed below:\n",
           static_cast<int>(failed.size()));
    for (const char* name : failed)
      printf("[  FAILED  ] %s\n", name);
  }
  fflush(stdout);
  return failed.empty() ? EXIT_SUCCESS : EXIT_FAILURE;
}
