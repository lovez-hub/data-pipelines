#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <processing.h>

#include <filesystem>
#include <random>
#include <fstream>
#include <sstream>

class OpenFilesTest : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto path = std::filesystem::temp_directory_path() /
                      ("pipeline-test-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(path));
    test_dir = path;

    file1_path = test_dir / "file1.txt";
    file2_path = test_dir / "file2.txt";

    std::ofstream f1(file1_path);
    f1 << "Test file 1 content" << std::endl;
    f1.close();

    std::ofstream f2(file2_path);
    f2 << "Test file 2 content" << std::endl;
    f2.close();
  }

  void TearDown() override {
    if (!test_dir.empty()) std::filesystem::remove_all(test_dir);
  }

  std::filesystem::path test_dir;
  std::filesystem::path file1_path;
  std::filesystem::path file2_path;
};

TEST_F(OpenFilesTest, OpenAndReadFiles) {
  std::vector<std::filesystem::path> files = {file1_path, file2_path};

  auto result = AsDataFlow(files) | OpenFiles() |
                Transform([](std::ifstream& file) {
                  std::ostringstream ss;
                  ss << file.rdbuf();
                  return ss.str();
                }) |
                AsVector();

  ASSERT_EQ(result.size(), 2);

  ASSERT_TRUE(result[0].find("Test file 1 content") != std::string::npos);

  ASSERT_TRUE(result[1].find("Test file 2 content") != std::string::npos);
}

TEST_F(OpenFilesTest, OpenFilesWithDir) {
  auto result = Dir(test_dir.string(), false) |
                Filter([](const std::filesystem::path& path) {
                  return std::filesystem::is_regular_file(path);
                }) |
                OpenFiles() | Transform([](std::ifstream& file) {
                  std::ostringstream ss;
                  ss << file.rdbuf();
                  return ss.str();
                }) |
                AsVector();

  ASSERT_EQ(result.size(), 2);

  bool found_file1 = false;
  bool found_file2 = false;

  for (const auto& content : result) {
    if (content.find("Test file 1 content") != std::string::npos) {
      found_file1 = true;
    }
    if (content.find("Test file 2 content") != std::string::npos) {
      found_file2 = true;
    }
  }

  ASSERT_TRUE(found_file1);
  ASSERT_TRUE(found_file2);
}
