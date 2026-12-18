#include "processing.h"
#include <iostream>

int main() {
  std::vector<std::string> lines;
  for (std::string line; std::getline(std::cin, line);) lines.push_back(line);

  auto counts = AsDataFlow(lines) | Split(" ,.!?") |
                Filter([](const std::string& word) { return !word.empty(); }) |
                AggregateByKey(
                    std::size_t{0},
                    [](const std::string&, std::size_t& count) { ++count; },
                    [](const std::string& word) { return word; }) |
                AsVector();
  for (const auto& [word, count] : counts) std::cout << word << ' ' << count << '\n';
}
