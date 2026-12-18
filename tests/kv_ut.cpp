#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <processing.h>

#include <string>

TEST(KVTest, BasicOperations) {
  KV<int, std::string> kv1{1, "test1"};
  KV<int, std::string> kv2{2, "test2"};
  KV<int, std::string> kv3{1, "test1"};

  ASSERT_EQ(kv1, kv3);
  ASSERT_NE(kv1, kv2);

  ASSERT_EQ(kv1.key, 1);
  ASSERT_EQ(kv1.value, "test1");

  kv1.key = 3;
  kv1.value = "modified";
  ASSERT_EQ(kv1.key, 3);
  ASSERT_EQ(kv1.value, "modified");

  ASSERT_NE(kv1, kv3);
}

TEST(KVTest, ComplexTypes) {
  struct ComplexKey {
    int id;
    std::string name;

    bool operator==(const ComplexKey& other) const {
      return id == other.id && name == other.name;
    }
  };

  struct ComplexValue {
    double value;
    std::vector<int> data;

    bool operator==(const ComplexValue& other) const {
      return value == other.value && data == other.data;
    }
  };

  ComplexKey key1{1, "test"};
  ComplexKey key2{1, "test"};
  ComplexValue value1{3.14, {1, 2, 3}};
  ComplexValue value2{2.71, {4, 5, 6}};

  KV<ComplexKey, ComplexValue> complex_kv1{key1, value1};
  KV<ComplexKey, ComplexValue> complex_kv2{key2, value1};
  KV<ComplexKey, ComplexValue> complex_kv3{key1, value2};

  ASSERT_EQ(complex_kv1, complex_kv2);

  ASSERT_NE(complex_kv1, complex_kv3);
}

TEST(KVTest, UsageInContainer) {
  std::vector<KV<int, std::string>> kv_vec;
  kv_vec.push_back({1, "one"});
  kv_vec.push_back({2, "two"});
  kv_vec.push_back({3, "three"});

  ASSERT_EQ(kv_vec.size(), 3);
  ASSERT_EQ(kv_vec[0].key, 1);
  ASSERT_EQ(kv_vec[0].value, "one");
  ASSERT_EQ(kv_vec[1].key, 2);
  ASSERT_EQ(kv_vec[1].value, "two");

  auto filtered =
      AsDataFlow(kv_vec) |
      Filter([](const KV<int, std::string>& kv) { return kv.key > 1; }) |
      AsVector();

  ASSERT_EQ(filtered.size(), 2);
  ASSERT_EQ(filtered[0].key, 2);
  ASSERT_EQ(filtered[1].key, 3);
}
