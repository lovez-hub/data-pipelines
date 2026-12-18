#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <processing.h>

#include <sstream>

TEST(OutTest, BasicOutput) {
  std::vector<int> input = {1, 2, 3, 4, 5};
  std::stringstream ss;

  auto flow = AsDataFlow(input) | Out(ss);

  ASSERT_EQ(ss.str(), "1 2 3 4 5 ");
}

TEST(OutTest, CustomDelimiter) {
  std::vector<std::string> input = {"Hello", "World", "Test"};
  std::stringstream ss;

  auto flow = AsDataFlow(input) | Write(ss, ',');

  ASSERT_EQ(ss.str(), "Hello,World,Test,");
}

TEST(OutTest, ComplexPipeline) {
  std::vector<int> input = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  std::stringstream ss;

  auto flow = AsDataFlow(input) | Filter([](int x) { return x % 2 == 0; }) |
              Transform([](int x) { return x * x; }) | Write(ss, '|');

  ASSERT_EQ(ss.str(), "4|16|36|64|100|");
}

TEST(OutTest, OutVsWrite) {
  std::vector<int> input = {1, 2, 3};
  std::stringstream ss1, ss2;

  AsDataFlow(input) | Out(ss1);
  AsDataFlow(input) | Write(ss2);

  ASSERT_EQ(ss1.str(), ss2.str());
}
