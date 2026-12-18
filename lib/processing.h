#pragma once

#include <algorithm>
#include <expected>
#include <filesystem>
#include <fstream>
#include <functional>
#include <list>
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
  using iterator = typename std::vector<T>::iterator;
  using const_iterator = typename std::vector<T>::const_iterator;
  using difference_type = std::ptrdiff_t;
  using size_type = std::size_t;

  virtual ~DataFlow() = default;
  virtual std::unique_ptr<DataFlowIterator<T>> GetIterator() = 0;

  class Iterator {
   public:
    using iterator_category = std::input_iterator_tag;
    using value_type = T;
    using difference_type = std::ptrdiff_t;
    using pointer = T*;
    using reference = T&;

    Iterator() : iterator_(nullptr), is_end_(true) {}
    Iterator(std::unique_ptr<DataFlowIterator<T>> iterator)
        : iterator_(std::move(iterator)), is_end_(false) {
      if (!iterator_->HasNext()) {
        is_end_ = true;
      } else {
        value_ = iterator_->Next();
      }
    }

    T operator*() const { return value_; }

    Iterator& operator++() {
      if (iterator_->HasNext()) {
        value_ = iterator_->Next();
      } else {
        is_end_ = true;
      }
      return *this;
    }

    bool operator==(const Iterator& other) const {
      return (is_end_ && other.is_end_);
    }

    bool operator!=(const Iterator& other) const { return !(*this == other); }

   private:
    std::unique_ptr<DataFlowIterator<T>> iterator_;
    bool is_end_;
    T value_;
  };

  Iterator begin() const {
    return Iterator(const_cast<DataFlow*>(this)->GetIterator());
  }
  Iterator end() const { return Iterator(); }

  size_t size() const {
    auto it = const_cast<DataFlow*>(this)->GetIterator();
    size_t count = 0;
    while (it->HasNext()) {
      it->Next();
      ++count;
    }
    return count;
  }

  bool empty() const {
    auto it = const_cast<DataFlow*>(this)->GetIterator();
    return !it->HasNext();
  }

  std::vector<T> ToVector() const {
    std::vector<T> result;
    auto it = const_cast<DataFlow*>(this)->GetIterator();
    while (it->HasNext()) {
      result.push_back(it->Next());
    }
    return result;
  }
};

template <typename Container>
class ContainerDataFlow : public DataFlow<typename Container::value_type> {
 public:
  using T = typename Container::value_type;

  explicit ContainerDataFlow(const Container& container)
      : container_(container) {}

  std::unique_ptr<DataFlowIterator<T>> GetIterator() override {
    if constexpr (std::is_same_v<T, std::stringstream> ||
                  std::is_same_v<T, std::istringstream> ||
                  std::is_same_v<T, std::ostringstream> ||
                  std::is_same_v<T, std::basic_stringstream<char>> ||
                  std::is_same_v<T, std::basic_istringstream<char>> ||
                  std::is_same_v<T, std::basic_ostringstream<char>>) {
      return std::make_unique<StringstreamContainerIterator>(container_);
    } else {
      return std::make_unique<ContainerIterator>(container_);
    }
  }

 private:
  class ContainerIterator : public DataFlowIterator<T> {
   public:
    explicit ContainerIterator(const Container& container)
        : container_(container), current_(container.begin()) {}

    bool HasNext() override { return current_ != container_.end(); }

    T Next() override { return *(current_++); }

   private:
    const Container& container_;
    typename Container::const_iterator current_;
  };

  class StringstreamContainerIterator : public DataFlowIterator<T> {
   public:
    explicit StringstreamContainerIterator(const Container& container)
        : current_index_(0), container_(container), content_extracted_(false) {}

    bool HasNext() override { return current_index_ < container_.size(); }

    T Next() override {
      if (!content_extracted_) {
        for (size_t i = 0; i < container_.size(); ++i) {
          contents_.push_back(container_[i].str());
        }
        content_extracted_ = true;
      }

      T result;
      result << contents_[current_index_++];
      return result;
    }

   private:
    size_t current_index_;
    const Container& container_;
    std::vector<std::string> contents_;
    bool content_extracted_;
  };

  const Container& container_;
};

template <typename Container>
auto AsDataFlow(const Container& container) {
  return ContainerDataFlow<Container>(container);
}

template <typename T, typename = void>
struct is_dataflow : std::false_type {};

template <typename T>
struct is_dataflow<T, std::void_t<decltype(std::declval<T>().GetIterator())>>
    : std::true_type {};

template <typename T>
inline constexpr bool is_dataflow_v = is_dataflow<T>::value;

template <typename T = void>
class AsVectorAdapter {
 public:
  template <typename Flow>
  auto operator()(Flow&& flow) const {
    if constexpr (is_dataflow_v<std::decay_t<Flow>>) {
      if constexpr (std::is_void_v<T>) {
        using ElementType = typename std::decay_t<Flow>::Iterator::value_type;
        std::vector<ElementType> result;
        auto it = flow.GetIterator();
        while (it->HasNext()) {
          result.push_back(it->Next());
        }
        return result;
      } else {
        std::vector<T> result;
        auto it = flow.GetIterator();
        while (it->HasNext()) {
          result.push_back(static_cast<T>(it->Next()));
        }
        return result;
      }
    } else {
      if constexpr (std::is_void_v<T>) {
        using ElementType = typename std::decay_t<Flow>::value_type;
        std::vector<ElementType> result;
        for (const auto& item : flow) {
          result.push_back(item);
        }
        return result;
      } else {
        std::vector<T> result;
        for (const auto& item : flow) {
          result.push_back(static_cast<T>(item));
        }
        return result;
      }
    }
  }
};

template <typename T = void>
auto AsVector() {
  return AsVectorAdapter<T>();
}

template <typename Container, typename Func>
auto TransformContainer(const Container& container, Func func) {
  using InputType = typename Container::value_type;
  using ResultType =
      decltype(std::invoke(func, std::declval<const InputType&>()));

  std::vector<ResultType> result;
  for (const auto& item : container) {
    result.push_back(std::invoke(func, item));
  }

  return result;
}

template <typename Func>
class TransformAdapter {
 public:
  explicit TransformAdapter(Func func) : func_(std::move(func)) {}

  template <typename Flow>
  auto operator()(Flow&& flow) const {
    if constexpr (is_dataflow_v<std::decay_t<Flow>>) {
      using InputType = typename std::decay_t<Flow>::Iterator::value_type;
      using ResultType = decltype(std::invoke(std::declval<Func>(),
                                              std::declval<InputType&>()));

      class TransformedFlow : public DataFlow<ResultType> {
       public:
        TransformedFlow(Flow&& source, Func func)
            : source_(std::move(source)), func_(func) {}

        class TransformedIterator : public DataFlowIterator<ResultType> {
         public:
          TransformedIterator(
              std::unique_ptr<DataFlowIterator<InputType>> source_iter,
              Func func)
              : source_iter_(std::move(source_iter)), func_(func) {}

          bool HasNext() override { return source_iter_->HasNext(); }

          ResultType Next() override {
            InputType value = source_iter_->Next();
            return std::invoke(func_, value);
          }

         private:
          std::unique_ptr<DataFlowIterator<InputType>> source_iter_;
          Func func_;
        };

        std::unique_ptr<DataFlowIterator<ResultType>> GetIterator() override {
          return std::make_unique<TransformedIterator>(source_.GetIterator(),
                                                       func_);
        }

       private:
        Flow source_;
        Func func_;
      };

      return TransformedFlow(std::forward<Flow>(flow), func_);
    } else {
      auto result = TransformContainer(flow, func_);
      return ContainerDataFlow<decltype(result)>(result);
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
    using T = typename std::decay_t<Flow>::Iterator::value_type;

    class FilteredFlow : public DataFlow<T> {
     public:
      FilteredFlow(Flow&& source, Predicate pred)
          : source_(std::move(source)), pred_(pred) {}

      class FilteredIterator : public DataFlowIterator<T> {
       public:
        FilteredIterator(std::unique_ptr<DataFlowIterator<T>> source_iter,
                         Predicate pred)
            : source_iter_(std::move(source_iter)), pred_(pred) {
          FindNext();
        }

        bool HasNext() override { return has_next_; }

        T Next() override {
          T result = next_value_;
          FindNext();
          return result;
        }

       private:
        void FindNext() {
          has_next_ = false;
          while (source_iter_->HasNext()) {
            T value = source_iter_->Next();
            if (pred_(value)) {
              next_value_ = value;
              has_next_ = true;
              break;
            }
          }
        }

        std::unique_ptr<DataFlowIterator<T>> source_iter_;
        Predicate pred_;
        bool has_next_ = false;
        T next_value_;
      };

      std::unique_ptr<DataFlowIterator<T>> GetIterator() override {
        return std::make_unique<FilteredIterator>(source_.GetIterator(), pred_);
      }

     private:
      Flow source_;
      Predicate pred_;
    };

    return FilteredFlow(std::forward<Flow>(flow), pred_);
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
  explicit SplitAdapter(const std::string& delimiters)
      : delimiters_(delimiters) {}

  template <typename Flow>
  auto operator()(Flow&& flow) const {
    class SplitFlow : public DataFlow<std::string> {
     public:
      SplitFlow(Flow&& source, const std::string& delimiters)
          : source_(std::move(source)), delimiters_(delimiters) {}

      class SplitIterator : public DataFlowIterator<std::string> {
       public:
        SplitIterator(std::unique_ptr<DataFlowIterator<
                          typename std::decay_t<Flow>::Iterator::value_type>>
                          source_iter,
                      const std::string& delimiters)
            : source_iter_(std::move(source_iter)), delimiters_(delimiters) {
          ReadNextStream();
        }

        bool HasNext() override {
          if (!current_tokens_.empty()) {
            return true;
          }
          ReadNextStream();
          return !current_tokens_.empty();
        }

        std::string Next() override {
          if (current_tokens_.empty()) {
            ReadNextStream();
          }
          if (current_tokens_.empty()) {
            return "";
          }
          std::string result = current_tokens_.front();
          current_tokens_.erase(current_tokens_.begin());
          return result;
        }

       private:
        void ReadNextStream() {
          while (source_iter_->HasNext() && current_tokens_.empty()) {
            auto stream_value = source_iter_->Next();
            std::string content;

            if constexpr (std::is_same_v<std::decay_t<decltype(stream_value)>,
                                         std::basic_stringstream<char>> ||
                          std::is_same_v<std::decay_t<decltype(stream_value)>,
                                         std::stringstream> ||
                          std::is_same_v<std::decay_t<decltype(stream_value)>,
                                         std::istringstream> ||
                          std::is_same_v<std::decay_t<decltype(stream_value)>,
                                         std::ostringstream>) {
              content = stream_value.str();
            } else if constexpr (std::is_same_v<
                                     std::decay_t<decltype(stream_value)>,
                                     std::string>) {
              content = stream_value;
            } else if constexpr (std::is_same_v<
                                     std::decay_t<decltype(stream_value)>,
                                     std::basic_ifstream<char>> ||
                                 std::is_same_v<
                                     std::decay_t<decltype(stream_value)>,
                                     std::ifstream>) {
              std::ostringstream ss;
              ss << stream_value.rdbuf();
              content = ss.str();
            } else {
              std::ostringstream ss;
              ss << stream_value;
              content = ss.str();
            }

            Split(content, delimiters_, current_tokens_);
          }
        }

        void Split(const std::string& str, const std::string& delimiters,
                   std::vector<std::string>& tokens) {
          std::size_t prev = 0, pos = 0;
          while ((pos = str.find_first_of(delimiters, prev)) !=
                 std::string::npos) {
            tokens.push_back(str.substr(prev, pos - prev));
            prev = pos + 1;
          }
          if (prev <= str.length()) {
            tokens.push_back(str.substr(prev));
          }
        }

        std::unique_ptr<
            DataFlowIterator<typename std::decay_t<Flow>::Iterator::value_type>>
            source_iter_;
        const std::string& delimiters_;
        std::vector<std::string> current_tokens_;
      };

      std::unique_ptr<DataFlowIterator<std::string>> GetIterator() override {
        return std::make_unique<SplitIterator>(source_.GetIterator(),
                                               delimiters_);
      }

     private:
      Flow source_;
      const std::string& delimiters_;
    };

    return SplitFlow(std::forward<Flow>(flow), delimiters_);
  }

 private:
  const std::string& delimiters_;
};

inline auto Split(const std::string& delimiters) {
  return SplitAdapter(delimiters);
}

template <typename Stream>
class WriteAdapter {
 public:
  explicit WriteAdapter(Stream& stream, char delimiter = ' ')
      : stream_(stream), delimiter_(delimiter) {}

  template <typename Flow>
  auto operator()(Flow&& flow) const {
    if constexpr (is_dataflow_v<std::decay_t<Flow>>) {
      auto it = flow.GetIterator();
      while (it->HasNext()) {
        stream_ << it->Next() << delimiter_;
      }
    } else {
      for (const auto& item : flow) {
        stream_ << item << delimiter_;
      }
    }
    return flow;
  }

 private:
  Stream& stream_;
  char delimiter_;
};

template <typename Stream>
auto Write(Stream& stream, char delimiter = ' ') {
  return WriteAdapter<Stream>(stream, delimiter);
}

class DropNulloptAdapter {
 public:
  template <typename Flow>
  auto operator()(Flow&& flow) const {
    using OptionalType = typename std::decay_t<Flow>::Iterator::value_type;
    using ValueType = typename OptionalType::value_type;

    class DropNulloptFlow : public DataFlow<ValueType> {
     public:
      explicit DropNulloptFlow(Flow&& source) : source_(std::move(source)) {}

      class DropNulloptIterator : public DataFlowIterator<ValueType> {
       public:
        explicit DropNulloptIterator(
            std::unique_ptr<DataFlowIterator<OptionalType>> source_iter)
            : source_iter_(std::move(source_iter)) {
          FindNext();
        }

        bool HasNext() override { return has_next_; }

        ValueType Next() override {
          ValueType result = next_value_.value();
          FindNext();
          return result;
        }

       private:
        void FindNext() {
          has_next_ = false;
          while (source_iter_->HasNext()) {
            OptionalType opt = source_iter_->Next();
            if (opt.has_value()) {
              next_value_ = opt;
              has_next_ = true;
              break;
            }
          }
        }

        std::unique_ptr<DataFlowIterator<OptionalType>> source_iter_;
        bool has_next_ = false;
        OptionalType next_value_;
      };

      std::unique_ptr<DataFlowIterator<ValueType>> GetIterator() override {
        return std::make_unique<DropNulloptIterator>(source_.GetIterator());
      }

     private:
      Flow source_;
    };

    return DropNulloptFlow(std::forward<Flow>(flow));
  }
};

inline auto DropNullopt() { return DropNulloptAdapter(); }

template <typename RightFlow, typename LeftKeyExtractor = nullptr_t,
          typename RightKeyExtractor = nullptr_t>
class JoinAdapter {
 public:
  explicit JoinAdapter(RightFlow right_flow)
      : right_flow_(std::move(right_flow)) {}

  JoinAdapter(RightFlow right_flow, LeftKeyExtractor left_key_extractor,
              RightKeyExtractor right_key_extractor)
      : right_flow_(std::move(right_flow)),
        left_key_extractor_(std::move(left_key_extractor)),
        right_key_extractor_(std::move(right_key_extractor)) {}

  template <typename LeftFlow>
  auto operator()(LeftFlow&& left_flow) const {
    using LeftType = typename std::decay_t<LeftFlow>::Iterator::value_type;
    using RightType = typename std::decay_t<RightFlow>::Iterator::value_type;

    if constexpr (std::is_same_v<LeftKeyExtractor, nullptr_t> &&
                  std::is_same_v<RightKeyExtractor, nullptr_t>) {
      using ResultType = JoinResult<typename LeftType::value_type,
                                    typename RightType::value_type>;

      std::unordered_map<typename LeftType::key_type,
                         typename RightType::value_type>
          right_map;
      auto right_iter =
          const_cast<JoinAdapter*>(this)->right_flow_.GetIterator();
      while (right_iter->HasNext()) {
        auto kv = right_iter->Next();
        right_map[kv.key] = kv.value;
      }

      class JoinFlowKV : public DataFlow<ResultType> {
       public:
        JoinFlowKV(std::decay_t<LeftFlow> left_flow,
                   std::unordered_map<typename LeftType::key_type,
                                      typename RightType::value_type>
                       right_map)
            : left_flow_(std::move(left_flow)),
              right_map_(std::move(right_map)) {}

        class JoinIteratorKV : public DataFlowIterator<ResultType> {
         public:
          JoinIteratorKV(
              std::unique_ptr<DataFlowIterator<LeftType>> left_iter,
              const std::unordered_map<typename LeftType::key_type,
                                       typename RightType::value_type>&
                  right_map)
              : left_iter_(std::move(left_iter)), right_map_(right_map) {}

          bool HasNext() override { return left_iter_->HasNext(); }

          ResultType Next() override {
            auto left = left_iter_->Next();
            auto it = right_map_.find(left.key);

            if (it != right_map_.end()) {
              return {left.value, std::optional<typename RightType::value_type>(
                                      it->second)};
            } else {
              return {left.value, std::nullopt};
            }
          }

         private:
          std::unique_ptr<DataFlowIterator<LeftType>> left_iter_;
          const std::unordered_map<typename LeftType::key_type,
                                   typename RightType::value_type>& right_map_;
        };

        std::unique_ptr<DataFlowIterator<ResultType>> GetIterator() override {
          return std::make_unique<JoinIteratorKV>(left_flow_.GetIterator(),
                                                  right_map_);
        }

       private:
        std::decay_t<LeftFlow> left_flow_;
        std::unordered_map<typename LeftType::key_type,
                           typename RightType::value_type>
            right_map_;
      };

      return JoinFlowKV(std::forward<LeftFlow>(left_flow),
                        std::move(right_map));
    } else {
      using KeyType = std::decay_t<decltype(std::invoke(
          left_key_extractor_, std::declval<LeftType&>()))>;
      using ResultType = JoinResult<LeftType, RightType>;

      std::unordered_map<KeyType, RightType> right_map;
      auto right_iter =
          const_cast<JoinAdapter*>(this)->right_flow_.GetIterator();
      while (right_iter->HasNext()) {
        auto right = right_iter->Next();
        KeyType key = std::invoke(right_key_extractor_, right);
        right_map[key] = right;
      }

      class JoinFlow : public DataFlow<ResultType> {
       public:
        JoinFlow(std::decay_t<LeftFlow> left_flow,
                 std::unordered_map<KeyType, RightType> right_map,
                 LeftKeyExtractor left_key_extractor)
            : left_flow_(std::move(left_flow)),
              right_map_(std::move(right_map)),
              left_key_extractor_(std::move(left_key_extractor)) {}

        class JoinIterator : public DataFlowIterator<ResultType> {
         public:
          JoinIterator(std::unique_ptr<DataFlowIterator<LeftType>> left_iter,
                       const std::unordered_map<KeyType, RightType>& right_map,
                       LeftKeyExtractor left_key_extractor)
              : left_iter_(std::move(left_iter)),
                right_map_(right_map),
                left_key_extractor_(std::move(left_key_extractor)) {}

          bool HasNext() override { return left_iter_->HasNext(); }

          ResultType Next() override {
            auto left = left_iter_->Next();
            KeyType key = std::invoke(left_key_extractor_, left);

            auto it = right_map_.find(key);
            if (it != right_map_.end()) {
              return {left, std::optional<RightType>(it->second)};
            } else {
              return {left, std::nullopt};
            }
          }

         private:
          std::unique_ptr<DataFlowIterator<LeftType>> left_iter_;
          const std::unordered_map<KeyType, RightType>& right_map_;
          LeftKeyExtractor left_key_extractor_;
        };

        std::unique_ptr<DataFlowIterator<ResultType>> GetIterator() override {
          return std::make_unique<JoinIterator>(
              left_flow_.GetIterator(), right_map_, left_key_extractor_);
        }

       private:
        std::decay_t<LeftFlow> left_flow_;
        std::unordered_map<KeyType, RightType> right_map_;
        LeftKeyExtractor left_key_extractor_;
      };

      return JoinFlow(std::forward<LeftFlow>(left_flow), std::move(right_map),
                      std::move(left_key_extractor_));
    }
  }

 private:
  std::decay_t<RightFlow> right_flow_;
  LeftKeyExtractor left_key_extractor_ = {};
  RightKeyExtractor right_key_extractor_ = {};
};

template <typename RightFlow>
auto Join(RightFlow&& right_flow) {
  return JoinAdapter<RightFlow>(std::forward<RightFlow>(right_flow));
}

template <typename RightFlow, typename LeftKeyExtractor,
          typename RightKeyExtractor>
auto Join(RightFlow&& right_flow, LeftKeyExtractor left_key_extractor,
          RightKeyExtractor right_key_extractor) {
  return JoinAdapter<RightFlow, LeftKeyExtractor, RightKeyExtractor>(
      std::forward<RightFlow>(right_flow), std::move(left_key_extractor),
      std::move(right_key_extractor));
}

template <typename Parser>
class SplitExpectedAdapter {
 public:
  explicit SplitExpectedAdapter(Parser parser) : parser_(std::move(parser)) {}

  template <typename Flow>
  auto operator()(Flow&& flow) const {
    using ExpectedType = typename std::decay_t<Flow>::Iterator::value_type;
    using ValueType = typename ExpectedType::value_type;
    using ErrorType = typename ExpectedType::error_type;

    std::vector<ExpectedType> all_values;
    {
      auto it = flow.GetIterator();
      while (it->HasNext()) {
        all_values.push_back(it->Next());
      }
    }

    std::vector<ErrorType> errors;
    std::vector<ValueType> values;

    for (const auto& item : all_values) {
      if (item.has_value()) {
        values.push_back(item.value());
      } else {
        errors.push_back(item.error());
      }
    }

    class UnexpectedFlow : public DataFlow<ErrorType> {
     public:
      explicit UnexpectedFlow(std::vector<ErrorType> errors)
          : errors_(std::move(errors)) {}

      class UnexpectedIterator : public DataFlowIterator<ErrorType> {
       public:
        explicit UnexpectedIterator(const std::vector<ErrorType>& errors)
            : errors_(errors), current_(0) {}

        bool HasNext() override { return current_ < errors_.size(); }

        ErrorType Next() override { return errors_[current_++]; }

       private:
        const std::vector<ErrorType>& errors_;
        size_t current_;
      };

      std::unique_ptr<DataFlowIterator<ErrorType>> GetIterator() override {
        return std::make_unique<UnexpectedIterator>(errors_);
      }

     private:
      std::vector<ErrorType> errors_;
    };

    class ExpectedFlow : public DataFlow<ValueType> {
     public:
      explicit ExpectedFlow(std::vector<ValueType> values)
          : values_(std::move(values)) {}

      class ExpectedIterator : public DataFlowIterator<ValueType> {
       public:
        explicit ExpectedIterator(const std::vector<ValueType>& values)
            : values_(values), current_(0) {}

        bool HasNext() override { return current_ < values_.size(); }

        ValueType Next() override { return values_[current_++]; }

       private:
        const std::vector<ValueType>& values_;
        size_t current_;
      };

      std::unique_ptr<DataFlowIterator<ValueType>> GetIterator() override {
        return std::make_unique<ExpectedIterator>(values_);
      }

     private:
      std::vector<ValueType> values_;
    };

    return std::pair<UnexpectedFlow, ExpectedFlow>(
        UnexpectedFlow(std::move(errors)), ExpectedFlow(std::move(values)));
  }

 private:
  Parser parser_;
};

template <typename Parser>
auto SplitExpected(Parser parser) {
  return SplitExpectedAdapter<Parser>(std::move(parser));
}

template <typename AccumulateValue, typename Aggregator, typename KeyExtractor>
class AggregateByKeyAdapter {
 public:
  AggregateByKeyAdapter(AccumulateValue initial_value, Aggregator aggregator,
                        KeyExtractor key_extractor)
      : initial_value_(initial_value),
        aggregator_(std::move(aggregator)),
        key_extractor_(std::move(key_extractor)) {}

  template <typename Flow>
  auto operator()(Flow&& flow) const {
    using InputType = typename std::decay_t<Flow>::Iterator::value_type;
    using KeyType =
        std::remove_cv_t<std::remove_reference_t<decltype(std::invoke(
            key_extractor_, std::declval<InputType>()))>>;
    using ResultType = std::pair<KeyType, AccumulateValue>;

    std::vector<KeyType> key_order;

    std::map<KeyType, AccumulateValue> aggregation_map;

    auto it = flow.GetIterator();
    while (it->HasNext()) {
      auto item = it->Next();
      auto key = std::invoke(key_extractor_, item);

      auto it_map = aggregation_map.find(key);
      if (it_map == aggregation_map.end()) {
        AccumulateValue value = initial_value_;
        std::invoke(aggregator_, item, value);
        aggregation_map.insert({key, value});
        key_order.push_back(key);
      } else {
        std::invoke(aggregator_, item, it_map->second);
      }
    }

    std::vector<ResultType> result;
    for (const auto& key : key_order) {
      auto it = aggregation_map.find(key);
      if (it != aggregation_map.end()) {
        result.push_back({it->first, it->second});
      }
    }

    auto container_result = std::make_shared<std::vector<ResultType>>(result);

    class AggregatedFlow : public DataFlow<ResultType> {
     public:
      explicit AggregatedFlow(std::shared_ptr<std::vector<ResultType>> data)
          : data_(data) {}

      class AggregatedIterator : public DataFlowIterator<ResultType> {
       public:
        explicit AggregatedIterator(const std::vector<ResultType>& data)
            : data_(data), pos_(0) {}

        bool HasNext() override { return pos_ < data_.size(); }

        ResultType Next() override { return data_[pos_++]; }

       private:
        const std::vector<ResultType>& data_;
        size_t pos_;
      };

      std::unique_ptr<DataFlowIterator<ResultType>> GetIterator() override {
        return std::make_unique<AggregatedIterator>(*data_);
      }

     private:
      std::shared_ptr<std::vector<ResultType>> data_;
    };

    return AggregatedFlow(container_result);
  }

 private:
  AccumulateValue initial_value_;
  Aggregator aggregator_;
  KeyExtractor key_extractor_;
};

template <typename AccumulateValue, typename Aggregator, typename KeyExtractor>
auto AggregateByKey(AccumulateValue initial_value, Aggregator aggregator,
                    KeyExtractor key_extractor) {
  return AggregateByKeyAdapter<AccumulateValue, Aggregator, KeyExtractor>(
      std::move(initial_value), std::move(aggregator),
      std::move(key_extractor));
}

template <typename Flow, typename Adapter,
          typename = std::enable_if_t<!std::is_same_v<Flow, int> &&
                                      !std::is_same_v<Adapter, int>>>
auto operator|(Flow&& flow, const Adapter& adapter) {
  return adapter(std::forward<Flow>(flow));
}

template <typename Stream>
auto Out(Stream& stream) {
  return Write(stream);
}

class DirAdapter {
 public:
  DirAdapter(const std::string& path, bool recursive)
      : path_(path), recursive_(recursive) {}

  auto operator()() const {
    class DirFlow : public DataFlow<std::filesystem::path> {
     public:
      DirFlow(const std::string& path, bool recursive)
          : path_(path), recursive_(recursive) {}

      class DirIterator : public DataFlowIterator<std::filesystem::path> {
       public:
        DirIterator(const std::string& path, bool recursive)
            : path_(path), recursive_(recursive) {
          if (recursive) {
            rec_iter_ = std::filesystem::recursive_directory_iterator(path);
            rec_end_ = std::filesystem::recursive_directory_iterator();
            using_recursive_ = true;
          } else {
            iter_ = std::filesystem::directory_iterator(path);
            end_ = std::filesystem::directory_iterator();
            using_recursive_ = false;
          }
        }

        bool HasNext() override {
          return using_recursive_ ? (rec_iter_ != rec_end_) : (iter_ != end_);
        }

        std::filesystem::path Next() override {
          std::filesystem::path result;
          if (using_recursive_) {
            result = *rec_iter_;
            ++rec_iter_;
          } else {
            result = *iter_;
            ++iter_;
          }
          return result;
        }

       private:
        std::string path_;
        bool recursive_;
        bool using_recursive_;
        std::filesystem::directory_iterator iter_;
        std::filesystem::directory_iterator end_;
        std::filesystem::recursive_directory_iterator rec_iter_;
        std::filesystem::recursive_directory_iterator rec_end_;
      };

      std::unique_ptr<DataFlowIterator<std::filesystem::path>> GetIterator()
          override {
        return std::make_unique<DirIterator>(path_, recursive_);
      }

     private:
      std::string path_;
      bool recursive_;
    };

    return DirFlow(path_, recursive_);
  }

 private:
  std::string path_;
  bool recursive_;
};

inline auto Dir(const std::string& path, bool recursive = false) {
  return DirAdapter(path, recursive)();
}

class OpenFilesAdapter {
 public:
  template <typename Flow>
  auto operator()(Flow&& flow) const {
    class OpenFilesFlow : public DataFlow<std::ifstream> {
     public:
      OpenFilesFlow(Flow&& source) : source_(std::move(source)) {}

      class OpenFilesIterator : public DataFlowIterator<std::ifstream> {
       public:
        OpenFilesIterator(
            std::unique_ptr<DataFlowIterator<std::filesystem::path>>
                source_iter)
            : source_iter_(std::move(source_iter)) {}

        bool HasNext() override { return source_iter_->HasNext(); }

        std::ifstream Next() override {
          auto path = source_iter_->Next();
          std::ifstream file(path);
          return file;
        }

       private:
        std::unique_ptr<DataFlowIterator<std::filesystem::path>> source_iter_;
      };

      std::unique_ptr<DataFlowIterator<std::ifstream>> GetIterator() override {
        return std::make_unique<OpenFilesIterator>(source_.GetIterator());
      }

     private:
      Flow source_;
    };

    return OpenFilesFlow(std::forward<Flow>(flow));
  }
};

inline auto OpenFiles() { return OpenFilesAdapter(); }
