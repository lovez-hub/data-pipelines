#include <gtest/gtest.h>
#include <processing.h>

#include <filesystem>
#include <list>
#include <sstream>
#include <string>
#include <vector>

TEST(DataFlowLifetime, TemporaryInputsAndDelimiters) {
  auto flow = AsDataFlow(std::vector<std::string>{"a,,b,", "", "c;d"}) |
              Split(std::string(",;"));
  const std::vector<std::string> expected{"a", "", "b", "", "", "c", "d"};
  EXPECT_EQ(flow.ToVector(), expected);
  EXPECT_EQ(flow.ToVector(), expected);
}

TEST(DataFlowLifetime, DirectTransformOwnsItsResults) {
  auto flow = std::vector<int>{1, 2, 3} | Transform([](int v) { return v + 1; });
  EXPECT_EQ(flow.ToVector(), (std::vector{2, 3, 4}));
}

TEST(DataFlowIterator, HasNextIsIdempotent) {
  std::vector<int> input{2, 4, 6};
  int inspected = 0;
  auto flow = AsDataFlow(input) | Filter([&](int) {
    ++inspected;
    return true;
  });
  auto it = flow.GetIterator();
  ASSERT_TRUE(it->HasNext());
  ASSERT_TRUE(it->HasNext());
  EXPECT_EQ(it->Next(), 2);
  EXPECT_EQ(inspected, 1);
  auto begin = flow.begin();
  EXPECT_TRUE(begin == begin);
}

TEST(DataFlowJoin, RepeatedKeysAndMissingMatches) {
  std::vector<KV<int, std::string>> left{{1, "x"}, {2, "y"}, {1, "z"}};
  std::vector<KV<int, int>> right{{1, 7}, {1, 8}, {3, 9}};
  auto result = AsDataFlow(left) | Join(AsDataFlow(right)) | AsVector();
  std::vector<JoinResult<std::string, int>> expected{
      {"x", 7}, {"x", 8}, {"y", std::nullopt}, {"z", 7}, {"z", 8}};
  EXPECT_EQ(result, expected);
}

TEST(DataFlowJoin, CustomKeysRetainInputOrder) {
  std::vector<int> left{2, 3};
  std::vector<std::string> right{"aa", "bb"};
  auto result = AsDataFlow(left) |
                Join(AsDataFlow(right), [](int n) { return n; },
                     [](const std::string& s) { return int(s.size()); }) |
                AsVector();
  ASSERT_EQ(result.size(), 3);
  EXPECT_EQ(result[0].joined, "aa");
  EXPECT_EQ(result[1].joined, "bb");
  EXPECT_FALSE(result[2].joined);
}

TEST(DataFlowOpenFiles, ReportsMissingFile) {
  std::vector<std::filesystem::path> paths{std::filesystem::path{}};
  auto files = AsDataFlow(paths) | OpenFiles();
  EXPECT_THROW(files.ToVector(), std::ios_base::failure);
}

TEST(DataFlowLifetime, NamedFlowCanFeedIndependentPipelines) {
  std::vector<std::string> input{"one","two"};
  auto source = AsDataFlow(input);
  auto sizes = source | Transform([](const std::string& value) { return value.size(); });
  auto first = source | Filter([](const std::string& value) { return value == "one"; });
  input.emplace_back("three");
  EXPECT_EQ(sizes.ToVector(), (std::vector<std::size_t>{3, 3, 5}));
  EXPECT_EQ(first.ToVector(), (std::vector<std::string>{"one"}));
}

TEST(DataFlowSplit, ReadsEachStreamIndependently) {
  std::list<std::istringstream> inputs;
  inputs.emplace_back("a:b");
  inputs.emplace_back("c::d:");
  auto flow = AsDataFlow(inputs) | Split(":");
  EXPECT_EQ(flow.ToVector(), (std::vector<std::string>{"a", "b", "c", "", "d", ""}));
  EXPECT_EQ(inputs.front().tellg(), 0);
}

TEST(DataFlowIterator, SupportsTypesWithoutDefaultConstructor) {
  struct Value {
    explicit Value(int v) : n(v) {}
    int n;
  };
  auto selected = AsDataFlow(std::vector{Value{2}, Value{4}}) |
                  Filter([](const Value& value) { return value.n > 2; });
  auto it = selected.begin();
  ASSERT_NE(it, selected.end());
  EXPECT_EQ(it->n, 4);
  EXPECT_EQ((it++)->n, 4);
  EXPECT_EQ(it, selected.end());
}

TEST(DataFlowSplit, ExpectedValuesAndErrorsCanBeReadIndependently) {
  auto parser = [](int v) -> std::expected<int, std::string> {
    if (v < 0) return std::unexpected(std::to_string(v));
    return v;
  };
  auto [errors, values] = AsDataFlow(std::vector{0, -2, 1, -3}) |
                          SplitExpected(parser);
  EXPECT_EQ(values.ToVector(), (std::vector{0, 1}));
  EXPECT_EQ(errors.ToVector(), (std::vector<std::string>{"-2", "-3"}));
}

TEST(DataFlowSplit, PreservesEmptyTokensAtFileBoundaries) {
  std::vector<std::string> lines{"a,b", "", "a", ",b,"};
  auto result = AsDataFlow(lines) | Split(",") | AsVector();
  EXPECT_EQ(result, (std::vector<std::string>{"a", "b", "", "a", "", "b", ""}));
}

TEST(DataFlowTransform, ReferencesBecomeOwnedResults) {
  auto words = AsDataFlow(std::vector<std::string>{"abc", "def"}) |
               Transform([](const std::string& word) -> const std::string& { return word; });
  auto first = words.GetIterator();
  EXPECT_EQ(first->Next(), "abc");
  EXPECT_EQ(first->Next(), "def");
  EXPECT_FALSE(first->HasNext());
  EXPECT_THROW(first->Next(), std::out_of_range);
}

TEST(DataFlowLifetime, IteratorKeepsTemporaryRangeAlive) {
  auto it = (AsDataFlow(std::vector{1, 2, 3}) |
             Transform([](int v) { return 2 * v; })).GetIterator();
  EXPECT_EQ(it->Next(), 2);
  EXPECT_EQ(it->Next(), 4);
  EXPECT_EQ(it->Next(), 6);
  EXPECT_FALSE(it->HasNext());
}
