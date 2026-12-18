#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <processing.h>

#include <filesystem>
#include <map>
#include <sstream>
#include <string>
#include <vector>

TEST(ComplexPipelineTest, TextProcessingPipeline) {
  std::vector<std::string> lines = {"Hello world! This is a test.",
                                    "Another test line with multiple words.",
                                    "Hello again from the test data."};

  auto result =
      AsDataFlow(lines) | Split(" ,.!?") |
      Filter([](const std::string& s) { return !s.empty(); }) |
      Transform([](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        return s;
      }) |
      AggregateByKey(
          size_t{0}, [](const std::string&, size_t& count) { ++count; },
          [](const std::string& word) { return word; }) |
      Filter([](const std::pair<std::string, size_t>& p) {
        return p.second > 1;
      }) |
      AsVector();

  ASSERT_EQ(result.size(), 2);

  std::map<std::string, size_t> result_map;
  for (const auto& p : result) {
    result_map[p.first] = p.second;
  }

  ASSERT_TRUE(result_map.find("test") != result_map.end());
  ASSERT_EQ(result_map["test"], 3);

  ASSERT_TRUE(result_map.find("hello") != result_map.end());
  ASSERT_EQ(result_map["hello"], 2);
}

TEST(ComplexPipelineTest, JoinAndTransformPipeline) {
  std::vector<KV<int, std::string>> users = {
      {1, "John"}, {2, "Alice"}, {3, "Bob"}, {4, "Jane"}};

  std::vector<KV<int, std::string>> roles = {
      {1, "Father"}, {2, "Mother"}, {4, "Daughter"}};

  auto result = AsDataFlow(users) | Join(AsDataFlow(roles)) |
                Filter([](const JoinResult<std::string, std::string>& jr) {
                  return jr.joined.has_value();
                }) |
                Transform([](const JoinResult<std::string, std::string>& jr) {
                  return std::make_pair(jr.base, jr.joined.value());
                }) |
                AsVector();

  ASSERT_EQ(result.size(), 3);

  std::map<std::string, std::string> result_map;
  for (const auto& p : result) {
    result_map[p.first] = p.second;
  }

  ASSERT_EQ(result_map["John"], "Father");
  ASSERT_EQ(result_map["Alice"], "Mother");
  ASSERT_EQ(result_map["Jane"], "Daughter");
  ASSERT_TRUE(result_map.find("Bob") == result_map.end());
}

TEST(ComplexPipelineTest, OptionalAndExpectedPipeline) {
  std::vector<std::optional<int>> data = {std::optional<int>(1), std::nullopt,
                                          std::optional<int>(3), std::nullopt,
                                          std::optional<int>(5)};

  auto parser = [](int val) -> std::expected<std::string, std::string> {
    if (val % 2 == 0) {
      return std::unexpected("Error: even number found");
    }
    return "Value: " + std::to_string(val);
  };

  auto [errors, values] =
      AsDataFlow(data) | DropNullopt() |
      Transform([&parser](int val) { return parser(val); }) |
      SplitExpected([](auto) { return true; });

  auto error_vector = errors | AsVector();
  auto value_vector = values | AsVector();

  ASSERT_EQ(error_vector.size(), 0);
  ASSERT_EQ(value_vector.size(), 3);

  ASSERT_THAT(value_vector,
              testing::ElementsAre("Value: 1", "Value: 3", "Value: 5"));
}
