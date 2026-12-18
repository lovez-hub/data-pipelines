#pragma once

#include <algorithm>
#include <expected>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

template <typename Key, typename Value>
struct KV {
  using key_type = Key;
  using value_type = Value;

  Key key;
  Value value;

  bool operator==(const KV& other) const {
    return key == other.key && value == other.value;
  }
};

template <typename Base, typename Joined>
struct JoinResult {
  Base base;
  std::optional<Joined> joined;

  JoinResult() : base(), joined(std::nullopt) {}

  template <typename OtherBase, typename OtherJoined>
  JoinResult(const JoinResult<OtherBase, OtherJoined>& other)
      : base(static_cast<Base>(other.base)),
        joined(other.joined.has_value()
                   ? std::optional<Joined>(
                         static_cast<Joined>(other.joined.value()))
                   : std::nullopt) {}

  JoinResult(const Base& b, const std::optional<Joined>& j)
      : base(b), joined(j) {}

  bool operator==(const JoinResult& other) const {
    return base == other.base && joined == other.joined;
  }

  template <typename OtherBase, typename OtherJoined>
  bool operator==(const JoinResult<OtherBase, OtherJoined>& other) const {
    return base == other.base &&
           ((!joined.has_value() && !other.joined.has_value()) ||
            (joined.has_value() && other.joined.has_value() &&
             joined.value() == other.joined.value()));
  }
};

template <typename T>
class DataFlowIterator {
 public:
  virtual ~DataFlowIterator() = default;
  virtual bool HasNext() = 0;
  virtual T Next() = 0;
};

template <typename T>
class DataFlow {
 public:
  using value_type = T;
  using reference = T&;
  using const_reference = const T&;
  using difference_type = std::ptrdiff_t;
  using size_type = std::size_t;

  virtual ~DataFlow() = default;
  virtual std::unique_ptr<DataFlowIterator<T>> GetIterator() const = 0;

  class Iterator {
    struct Cursor {
      std::unique_ptr<DataFlowIterator<T>> source;
      std::optional<T> value;

      void advance() {
        if (source->HasNext()) {
          value.emplace(source->Next());
        } else {
          value.reset();
        }
      }
    };

    struct Previous {
      T value;
      const T& operator*() const { return value; }
      const T* operator->() const { return std::addressof(value); }
    };

    std::shared_ptr<Cursor> cursor_;
    bool finished() const { return !cursor_ || !cursor_->value; }

   public:
    using iterator_category = std::input_iterator_tag;
    using value_type = T;
    using difference_type = std::ptrdiff_t;
    using pointer = T*;
    using reference = T&;

    Iterator() = default;
    explicit Iterator(std::unique_ptr<DataFlowIterator<T>> source)
        : cursor_(std::make_shared<Cursor>(std::move(source), std::nullopt)) {
      cursor_->advance();
    }

    reference operator*() const { return cursor_->value.value(); }
    pointer operator->() const { return std::addressof(**this); }

    Iterator& operator++() {
      cursor_->advance();
      return *this;
    }

    Previous operator++(int) {
      Previous old{std::move(**this)};
      ++*this;
      return old;
    }

    bool operator==(const Iterator& other) const {
      return cursor_ == other.cursor_ || (finished() && other.finished());
    }
  };

  using iterator = Iterator;
  using const_iterator = Iterator;

  Iterator begin() const { return Iterator(GetIterator()); }
  Iterator end() const { return {}; }

  std::size_t size() const {
    auto it = GetIterator();
    std::size_t count = 0;
    while (it->HasNext()) {
      it->Next();
      ++count;
    }
    return count;
  }

  bool empty() const { return !GetIterator()->HasNext(); }

  std::vector<T> ToVector() const {
    std::vector<T> result;
    auto it = GetIterator();
    while (it->HasNext()) result.push_back(it->Next());
    return result;
  }
};

namespace flow_detail {
template <typename T, typename Pull>
class BufferedIterator final : public DataFlowIterator<T> {
 public:
  explicit BufferedIterator(Pull pull) : pull_(std::move(pull)) {}

  bool HasNext() override {
    if (!pending_ && !finished_) {
      auto value = pull_();
      if (value) pending_.emplace(std::move(*value));
      else finished_ = true;
    }
    return pending_.has_value();
  }

  T Next() override {
    if (!HasNext()) throw std::out_of_range("End of data flow");
    T value = std::move(*pending_);
    pending_.reset();
    return value;
  }

 private:
  Pull pull_;
  std::optional<T> pending_;
  bool finished_ = false;
};

template <typename T, typename Factory>
class LazyFlow final : public DataFlow<T> {
 public:
  explicit LazyFlow(Factory factory) : factory_(std::move(factory)) {}

  std::unique_ptr<DataFlowIterator<T>> GetIterator() const override {
    using Pull = decltype(factory_());
    return std::make_unique<BufferedIterator<T, Pull>>(factory_());
  }

 private:
  Factory factory_;
};

template <typename T, typename Factory>
auto make_flow(Factory factory) {
  return LazyFlow<T, Factory>(std::move(factory));
}
}

template <typename Container>
class ContainerDataFlow : public DataFlow<typename Container::value_type> {
 public:
  using T = typename Container::value_type;

  explicit ContainerDataFlow(const Container& data)
      : data_(std::shared_ptr<const Container>{}, std::addressof(data)) {}

  explicit ContainerDataFlow(Container&& data)
      : data_(std::make_shared<Container>(std::move(data))) {}

  std::unique_ptr<DataFlowIterator<T>> GetIterator() const override {
    auto next = [data = data_, it = data_->begin()]() mutable -> std::optional<T> {
      if (it == data->end()) return std::nullopt;
      if constexpr (std::is_same_v<T, std::stringstream> ||
                    std::is_same_v<T, std::istringstream> ||
                    std::is_same_v<T, std::ostringstream>) {
        return T((it++)->str());
      } else {
        return std::optional<T>(std::in_place, *it++);
      }
    };
    return std::make_unique<flow_detail::BufferedIterator<T, decltype(next)>>(
        std::move(next));
  }

 private:
  std::shared_ptr<const Container> data_;
};

template <typename Container>
auto AsDataFlow(Container&& container) {
  return ContainerDataFlow<std::decay_t<Container>>(std::forward<Container>(container));
}

template <typename T>
auto AsDataFlow(std::initializer_list<T> items) {
  return AsDataFlow(std::vector<T>(items));
}

template <typename T>
inline constexpr bool is_dataflow_v = requires(const T& flow) { flow.GetIterator(); };

template <typename Flow, typename Adapter>
  requires requires(Flow&& flow, const Adapter& adapter) {
    adapter(std::forward<Flow>(flow));
  }
auto operator|(Flow&& flow, const Adapter& adapter) {
  return adapter(std::forward<Flow>(flow));
}

template <typename T = void>
class AsVectorAdapter {
 public:
  template <typename Flow>
  auto operator()(Flow&& flow) const {
    using Input = typename std::decay_t<Flow>::value_type;
    using Output = std::conditional_t<std::is_void_v<T>, Input, T>;
    std::vector<Output> result;
    if constexpr (is_dataflow_v<std::decay_t<Flow>>) {
      auto it = flow.GetIterator();
      while (it->HasNext()) result.emplace_back(it->Next());
    } else {
      for (const auto& item : flow) result.emplace_back(item);
    }
    return result;
  }
};

template <typename T = void>
auto AsVector() {
  return AsVectorAdapter<T>();
}

template <typename Func>
class TransformAdapter {
 public:
  explicit TransformAdapter(Func func) : func_(std::move(func)) {}

  template <typename Flow>
  auto operator()(Flow&& flow) const {
    if constexpr (!is_dataflow_v<std::decay_t<Flow>>) {
      return (*this)(AsDataFlow(std::forward<Flow>(flow)));
    } else {
      using Input = typename std::decay_t<Flow>::value_type;
      using Result = std::decay_t<std::invoke_result_t<Func&, Input&>>;
      return flow_detail::make_flow<Result>(
          [source = std::forward<Flow>(flow), func = func_] {
            return [it = source.GetIterator(), func]() mutable -> std::optional<Result> {
              if (!it->HasNext()) return std::nullopt;
              auto item = it->Next();
              return std::optional<Result>(std::in_place, std::invoke(func, item));
            };
          });
    }
  }

 private:
  Func func_;
};

template <typename Func>
auto Transform(Func func) {
  return TransformAdapter<Func>(std::move(func));
}

template <typename Predicate>
class FilterAdapter {
 public:
  explicit FilterAdapter(Predicate pred) : pred_(std::move(pred)) {}

  template <typename Flow>
  auto operator()(Flow&& flow) const {
    using T = typename std::decay_t<Flow>::value_type;
    return flow_detail::make_flow<T>(
        [source = std::forward<Flow>(flow), pred = pred_] {
          return [it = source.GetIterator(), pred]() mutable -> std::optional<T> {
            while (it->HasNext()) {
              auto item = it->Next();
              if (std::invoke(pred, item)) return item;
            }
            return std::nullopt;
          };
        });
  }

 private:
  Predicate pred_;
};

template <typename Predicate>
auto Filter(Predicate pred) {
  return FilterAdapter<Predicate>(std::move(pred));
}

class SplitAdapter {
 public:
  explicit SplitAdapter(std::string delimiters) : delimiters_(std::move(delimiters)) {}

  template <typename Flow>
  auto operator()(Flow&& flow) const {
    using Input = typename std::decay_t<Flow>::value_type;
    using Stream = std::conditional_t<std::is_base_of_v<std::istream, Input>,
                                      Input, std::istringstream>;
    return flow_detail::make_flow<std::string>(
        [source = std::forward<Flow>(flow), delimiters = delimiters_] {
          return [it = source.GetIterator(), delimiters, current = std::optional<Stream>{}]()
                     mutable -> std::optional<std::string> {
            if (!current) {
              if (!it->HasNext()) return std::nullopt;
              if constexpr (std::is_constructible_v<Stream, Input>) {
                current.emplace(it->Next());
              } else if constexpr (requires(Input input) { input.str(); }) {
                current.emplace(it->Next().str());
              } else {
                std::ostringstream text;
                text << it->Next();
                current.emplace(std::move(text).str());
              }
            }
            std::string token;
            char ch;
            while (current->get(ch)) {
              if (delimiters.find(ch) != std::string::npos) return token;
              token += ch;
            }
            if (current->bad()) throw std::ios_base::failure("Cannot read input");
            current.reset();
            return token;
          };
        });
  }

 private:
  std::string delimiters_;
};

inline auto Split(std::string delimiters) {
  return SplitAdapter(std::move(delimiters));
}

template <typename Stream>
class WriteAdapter {
 public:
  explicit WriteAdapter(Stream& stream, char delimiter = ' ')
      : stream_(stream), delimiter_(delimiter) {}

  template <typename Flow>
  auto operator()(Flow&& flow) const {
    for (const auto& item : flow) stream_ << item << delimiter_;
    if (!stream_) throw std::ios_base::failure("Cannot write output");
    return std::forward<Flow>(flow);
  }

 private:
  Stream& stream_;
  char delimiter_;
};

template <typename Stream>
auto Write(Stream& stream, char delimiter = ' ') {
  return WriteAdapter<Stream>(stream, delimiter);
}

template <typename Stream>
auto Out(Stream& stream) {
  return Write(stream);
}

inline auto DropNullopt() {
  return [](auto&& flow) {
    return std::forward<decltype(flow)>(flow) |
           Filter([](const auto& item) { return item.has_value(); }) |
           Transform([](auto& item) { return std::move(*item); });
  };
}

namespace flow_detail {
template <typename LeftFlow, typename RightFlow, typename GetLeftKey,
          typename GetRightKey, typename GetValue>
auto left_join(LeftFlow&& left, const RightFlow& right, GetLeftKey left_key,
               GetRightKey right_key, GetValue value) {
  using Left = typename std::decay_t<LeftFlow>::value_type;
  using Right = typename RightFlow::value_type;
  using Key = std::decay_t<std::invoke_result_t<GetLeftKey&, Left&>>;
  using Base = std::decay_t<std::invoke_result_t<GetValue&, Left&>>;
  using Joined = std::decay_t<std::invoke_result_t<GetValue&, Right&>>;
  using Result = JoinResult<Base, Joined>;
  using Index = std::unordered_map<Key, std::vector<Joined>>;

  auto index = std::make_shared<Index>();
  auto rows = right.GetIterator();
  while (rows->HasNext()) {
    auto item = rows->Next();
    auto key = std::invoke(right_key, item);
    (*index)[key].push_back(std::move(value(item)));
  }

  return make_flow<Result>(
      [source = std::forward<LeftFlow>(left), index, left_key, value] {
        return [it = source.GetIterator(), index, left_key, value,
                group = index->end(), offset = std::size_t{},
                base = std::optional<Base>{}]() mutable -> std::optional<Result> {
          if (group == index->end() || offset == group->second.size()) {
            if (!it->HasNext()) return std::nullopt;
            auto item = it->Next();
            group = index->find(std::invoke(left_key, item));
            base.emplace(std::move(value(item)));
            offset = 0;
            if (group == index->end()) return Result(*base, std::nullopt);
          }
          return Result(*base, group->second[offset++]);
        };
      });
}
}

template <typename RightFlow>
auto Join(RightFlow&& right_flow) {
  return [right = std::forward<RightFlow>(right_flow)](auto&& left) {
    auto key = [](const auto& item) { return item.key; };
    return flow_detail::left_join(
        std::forward<decltype(left)>(left), right, key, key,
        [](auto& item) -> auto& { return item.value; });
  };
}

template <typename RightFlow, typename LeftKeyExtractor, typename RightKeyExtractor>
auto Join(RightFlow&& right_flow, LeftKeyExtractor left_key, RightKeyExtractor right_key) {
  return [right = std::forward<RightFlow>(right_flow),
          left_key = std::move(left_key), right_key = std::move(right_key)](auto&& left) {
    return flow_detail::left_join(
        std::forward<decltype(left)>(left), right, left_key, right_key,
        [](auto& item) -> auto& { return item; });
  };
}

inline auto SplitExpected() {
  return [](auto source) {
    auto errors = source | Filter([](const auto& item) { return !item.has_value(); }) |
                  Transform([](auto& item) { return std::move(item.error()); });
    auto values = std::move(source) | DropNullopt();
    return std::make_pair(std::move(errors), std::move(values));
  };
}

template <typename Parser>
auto SplitExpected(Parser parser) {
  return [parser = std::move(parser)](auto&& flow) {
    using Input = typename std::decay_t<decltype(flow)>::value_type;
    if constexpr (requires { typename Input::error_type; }) {
      return std::forward<decltype(flow)>(flow) | SplitExpected();
    } else {
      return std::forward<decltype(flow)>(flow) | Transform(parser) | SplitExpected();
    }
  };
}

template <typename AccumulateValue, typename Aggregator, typename KeyExtractor>
auto AggregateByKey(AccumulateValue initial, Aggregator aggregator, KeyExtractor key) {
  return [initial = std::move(initial), aggregator = std::move(aggregator),
          key = std::move(key)](auto&& flow) {
    using Input = typename std::decay_t<decltype(flow)>::value_type;
    using Key = std::decay_t<std::invoke_result_t<const KeyExtractor&, Input&>>;
    std::map<Key, std::size_t> positions;
    std::vector<std::pair<Key, AccumulateValue>> result;
    auto it = flow.GetIterator();
    while (it->HasNext()) {
      auto item = it->Next();
      auto [pos, inserted] = positions.try_emplace(std::invoke(key, item), result.size());
      if (inserted) result.emplace_back(pos->first, initial);
      std::invoke(aggregator, item, result[pos->second].second);
    }
    return AsDataFlow(std::move(result));
  };
}

inline auto Dir(const std::string& path, bool recursive = false) {
  namespace fs = std::filesystem;
  return flow_detail::make_flow<fs::path>([path, recursive] {
    fs::directory_iterator direct;
    fs::recursive_directory_iterator nested;
    if (recursive) nested = fs::recursive_directory_iterator(path);
    else direct = fs::directory_iterator(path);
    return [direct = std::move(direct), nested = std::move(nested)]()
               mutable -> std::optional<fs::path> {
      if (direct != fs::directory_iterator{}) {
        auto file = direct->path();
        ++direct;
        return file;
      }
      if (nested != fs::recursive_directory_iterator{}) {
        auto file = nested->path();
        ++nested;
        return file;
      }
      return std::nullopt;
    };
  });
}

inline auto OpenFiles() {
  return Transform([](const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file) throw std::ios_base::failure("Cannot open file: " + path.string());
    return file;
  });
}
