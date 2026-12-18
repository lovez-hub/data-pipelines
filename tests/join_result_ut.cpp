#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <processing.h>

#include <optional>
#include <string>

TEST(JoinResultTest, BasicOperations) {
  JoinResult<int, std::string> jr1{42, std::string("test")};
  JoinResult<int, std::string> jr2{42, std::nullopt};
  JoinResult<int, std::string> jr3{42, std::string("test")};
  JoinResult<int, std::string> jr4{24, std::string("test")};

  ASSERT_EQ(jr1, jr3);

  ASSERT_NE(jr1, jr4);

  ASSERT_NE(jr1, jr2);

  ASSERT_EQ(jr1.base, 42);
  ASSERT_TRUE(jr1.joined.has_value());
  ASSERT_EQ(jr1.joined.value(), "test");

  ASSERT_FALSE(jr2.joined.has_value());
}

TEST(JoinResultTest, ConversionConstructor) {
  JoinResult<int, std::string> jr1{42, std::string("test")};
  JoinResult<long, std::string> jr2(jr1);

  ASSERT_EQ(jr2.base, 42L);
  ASSERT_TRUE(jr2.joined.has_value());
  ASSERT_EQ(jr2.joined.value(), "test");

  JoinResult<int, std::string> jr3{42, std::nullopt};
  JoinResult<long, std::string> jr4(jr3);

  ASSERT_EQ(jr4.base, 42L);
  ASSERT_FALSE(jr4.joined.has_value());

  JoinResult<int, int> jr5{42, 24};
  JoinResult<int, long> jr6(jr5);

  ASSERT_EQ(jr6.base, 42);
  ASSERT_TRUE(jr6.joined.has_value());
  ASSERT_EQ(jr6.joined.value(), 24L);
}

TEST(JoinResultTest, TemplateComparison) {
  JoinResult<int, std::string> jr1{42, std::string("test")};
  JoinResult<long, std::string> jr2{42L, std::string("test")};

  ASSERT_EQ(jr1, jr2);

  jr2.base = 43L;
  ASSERT_NE(jr1, jr2);

  JoinResult<int, std::string> jr3{42, std::nullopt};
  JoinResult<long, std::string> jr4{42L, std::nullopt};

  ASSERT_EQ(jr3, jr4);

  ASSERT_NE(jr1, jr4);
  ASSERT_NE(jr3, jr2);
}

TEST(JoinResultTest, UsageInContainers) {
  std::vector<JoinResult<int, std::string>> results;

  results.push_back({1, "one"});
  results.push_back({2, "two"});
  results.push_back({3, std::nullopt});

  ASSERT_EQ(results.size(), 3);
  ASSERT_EQ(results[0].base, 1);
  ASSERT_TRUE(results[0].joined.has_value());
  ASSERT_EQ(results[0].joined.value(), "one");
  ASSERT_FALSE(results[2].joined.has_value());

  auto filtered = AsDataFlow(results) |
                  Filter([](const JoinResult<int, std::string>& jr) {
                    return jr.joined.has_value();
                  }) |
                  AsVector();

  ASSERT_EQ(filtered.size(), 2);
  ASSERT_EQ(filtered[0].base, 1);
  ASSERT_EQ(filtered[1].base, 2);
}
