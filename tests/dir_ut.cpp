#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <processing.h>

#include <filesystem>
#include <random>
#include <fstream>

class DirTest : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto path = std::filesystem::temp_directory_path() /
                      ("pipeline-test-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(path));
    test_dir = path;

    std::filesystem::path file1 = test_dir / "file1.txt";
    std::filesystem::path file2 = test_dir / "file2.txt";

    std::ofstream f1(file1);
    f1 << "Test file 1" << std::endl;
    f1.close();

    std::ofstream f2(file2);
    f2 << "Test file 2" << std::endl;
    f2.close();

    subdir = test_dir / "subdir";
    std::filesystem::create_directory(subdir);

    std::filesystem::path file3 = subdir / "file3.txt";

    std::ofstream f3(file3);
    f3 << "Test file 3" << std::endl;
    f3.close();
  }

  void TearDown() override {
    if (!test_dir.empty()) std::filesystem::remove_all(test_dir);
  }

  std::filesystem::path test_dir;
  std::filesystem::path subdir;
};

TEST_F(DirTest, NonRecursiveDir) {
  auto result = Dir(test_dir.string(), false) | AsVector();

  ASSERT_EQ(result.size(), 3);

  for (const auto& path : result) {
    ASSERT_TRUE(path.string().find(test_dir.string()) != std::string::npos);
  }

  bool found_subdir = false;
  for (const auto& path : result) {
    if (path == subdir) {
      found_subdir = true;
      break;
    }
  }
  ASSERT_TRUE(found_subdir);
}

TEST_F(DirTest, RecursiveDir) {
  auto result = Dir(test_dir.string(), true) | AsVector();

  ASSERT_EQ(result.size(), 4);

  for (const auto& path : result) {
    ASSERT_TRUE(path.string().find(test_dir.string()) != std::string::npos);
  }

  std::filesystem::path file3 = subdir / "file3.txt";
  bool found_file3 = false;
  for (const auto& path : result) {
    if (path == file3) {
      found_file3 = true;
      break;
    }
  }
  ASSERT_TRUE(found_file3);
}
