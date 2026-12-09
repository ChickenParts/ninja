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

#ifndef NINJA_TEST_DOS32_H_
#define NINJA_TEST_DOS32_H_

// A small googletest-compatible framework for the NINJA_DOS32 build of
// ninja_test. GoogleTest needs wide-character support that the dos32 runtime
// does not have yet (ChickenParts/llvm issue; see misc/dos32/README.md), so
// this restores, with extensions, the framework Ninja itself shipped from
// 2014 to 2019 (src/test.h before commit 836abff). It covers what Ninja's
// tests use: TEST, TEST_F, the EXPECT_/ASSERT_ comparisons, EXPECT_STREQ,
// ASSERT_STRNE, ASSERT_NO_FATAL_FAILURE, streaming notes with operator<<,
// and --gtest_filter with ':'-separated positive and negative patterns.

#include <string.h>

#include <sstream>
#include <string>
#include <type_traits>
#include <utility>

namespace testing {

// Text describing the operands of the last failed comparison; Test::Check
// prints and clears it.
extern std::string g_failure_detail;

template <class T, class = void>
struct IsPrintable : std::false_type {};
template <class T>
struct IsPrintable<T, std::void_t<decltype(std::declval<std::ostream&>()
                                           << std::declval<const T&>())>>
    : std::true_type {};

template <class T>
void PrintOperand(std::ostringstream* out, const T& value) {
  if constexpr (IsPrintable<T>::value)
    *out << value;
  else
    *out << "<unprintable>";
}

// Called only after a comparison failed, so NULL operands are never
// compared here, only printed. Always returns false.
template <class A, class B>
bool DescribeOperands(const A& a, const B& b) {
  std::ostringstream out;
  out << "  left: ";
  PrintOperand(&out, a);
  out << "\n  right: ";
  PrintOperand(&out, b);
  g_failure_detail = out.str();
  return false;
}

class Test {
 public:
  Test() : failed_(false), assertion_failures_(0) {}
  virtual ~Test() {}
  virtual void SetUp() {}
  virtual void TearDown() {}
  virtual void TestBody() = 0;

  bool Failed() const { return failed_; }
  int AssertionFailures() const { return assertion_failures_; }
  void AddAssertionFailure() { assertion_failures_++; }
  bool Check(bool condition, const char* file, int line, const char* error);

 private:
  bool failed_;
  int assertion_failures_;
};

/// Collects a note streamed after a failed assertion with operator<<.
class Message {
 public:
  Message& operator<<(const char* text) {
    text_ += text ? text : "(null)";
    return *this;
  }
  Message& operator<<(const std::string& text) {
    text_ += text;
    return *this;
  }
  Message& operator<<(char c) {
    text_ += c;
    return *this;
  }
  template <typename T>
  typename std::enable_if<std::is_arithmetic<T>::value, Message&>::type
  operator<<(T value) {
    text_ += std::to_string(value);
    return *this;
  }
  template <typename T>
  typename std::enable_if<!std::is_arithmetic<T>::value, Message&>::type
  operator<<(const T&) {
    return *this;
  }
  ~Message();

 private:
  std::string text_;
};

/// Lets an ASSERT_ macro end in "return Voidify() & Message() << ...".
struct Voidify {
  void operator&(const Message&) {}
};

}  // namespace testing

void RegisterTest(testing::Test* (*)(), const char*);

extern testing::Test* g_current_test;

#define NINJA_TEST_(fixture, cls, name)                                \
  struct cls : public fixture {                                        \
    static testing::Test* Create() { return g_current_test = new cls; } \
    void TestBody() override;                                          \
  };                                                                   \
  struct Register##cls {                                               \
    Register##cls() { RegisterTest(cls::Create, name); }               \
  };                                                                   \
  static Register##cls g_register_##cls;                               \
  void cls::TestBody()

#define TEST_F(x, y) NINJA_TEST_(x, x##_##y##_Test, #x "." #y)
#define TEST(x, y) NINJA_TEST_(testing::Test, x##_##y##_Test, #x "." #y)

// "switch (0) case 0: default:" keeps a following else from binding to the
// macro's if, as in googletest.
#define NINJA_EXPECT_(condition, text)                                  \
  switch (0)                                                            \
  case 0:                                                               \
  default:                                                              \
    if (g_current_test->Check(static_cast<bool>(condition), __FILE__,   \
                              __LINE__, text))                          \
      ;                                                                 \
    else                                                                \
      testing::Message()

#define NINJA_ASSERT_(condition, text)                                  \
  switch (0)                                                            \
  case 0:                                                               \
  default:                                                              \
    if (g_current_test->Check(static_cast<bool>(condition), __FILE__,   \
                              __LINE__, text))                          \
      ;                                                                 \
    else                                                                \
      return g_current_test->AddAssertionFailure(),                     \
             testing::Voidify() & testing::Message()

#define EXPECT_EQ(a, b) \
  NINJA_EXPECT_(((a) == (b)) || testing::DescribeOperands((a), (b)), #a " == " #b)
#define EXPECT_NE(a, b) \
  NINJA_EXPECT_(((a) != (b)) || testing::DescribeOperands((a), (b)), #a " != " #b)
#define EXPECT_GT(a, b) \
  NINJA_EXPECT_(((a) > (b)) || testing::DescribeOperands((a), (b)), #a " > " #b)
#define EXPECT_LT(a, b) \
  NINJA_EXPECT_(((a) < (b)) || testing::DescribeOperands((a), (b)), #a " < " #b)
#define EXPECT_GE(a, b) \
  NINJA_EXPECT_(((a) >= (b)) || testing::DescribeOperands((a), (b)), #a " >= " #b)
#define EXPECT_LE(a, b) \
  NINJA_EXPECT_(((a) <= (b)) || testing::DescribeOperands((a), (b)), #a " <= " #b)
#define EXPECT_TRUE(a) NINJA_EXPECT_(a, #a)
#define EXPECT_FALSE(a) NINJA_EXPECT_(!(a), "!(" #a ")")
#define EXPECT_STREQ(a, b) \
  NINJA_EXPECT_(strcmp((a), (b)) == 0, #a " streq " #b)
#define EXPECT_STRNE(a, b) \
  NINJA_EXPECT_(strcmp((a), (b)) != 0, #a " strne " #b)

#define ASSERT_EQ(a, b) \
  NINJA_ASSERT_(((a) == (b)) || testing::DescribeOperands((a), (b)), #a " == " #b)
#define ASSERT_NE(a, b) \
  NINJA_ASSERT_(((a) != (b)) || testing::DescribeOperands((a), (b)), #a " != " #b)
#define ASSERT_GT(a, b) \
  NINJA_ASSERT_(((a) > (b)) || testing::DescribeOperands((a), (b)), #a " > " #b)
#define ASSERT_LT(a, b) \
  NINJA_ASSERT_(((a) < (b)) || testing::DescribeOperands((a), (b)), #a " < " #b)
#define ASSERT_GE(a, b) \
  NINJA_ASSERT_(((a) >= (b)) || testing::DescribeOperands((a), (b)), #a " >= " #b)
#define ASSERT_LE(a, b) \
  NINJA_ASSERT_(((a) <= (b)) || testing::DescribeOperands((a), (b)), #a " <= " #b)
#define ASSERT_TRUE(a) NINJA_ASSERT_(a, #a)
#define ASSERT_FALSE(a) NINJA_ASSERT_(!(a), "!(" #a ")")
#define ASSERT_STREQ(a, b) \
  NINJA_ASSERT_(strcmp((a), (b)) == 0, #a " streq " #b)
#define ASSERT_STRNE(a, b) \
  NINJA_ASSERT_(strcmp((a), (b)) != 0, #a " strne " #b)

#define ASSERT_NO_FATAL_FAILURE(a)                             \
  do {                                                         \
    int ninja_fail_count_ = g_current_test->AssertionFailures(); \
    a;                                                         \
    if (ninja_fail_count_ != g_current_test->AssertionFailures()) { \
      g_current_test->AddAssertionFailure();                   \
      return;                                                  \
    }                                                          \
  } while (0)

#endif  // NINJA_TEST_DOS32_H_
