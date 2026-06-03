#pragma once
// Diagnostics — a small multi-message accumulator threaded through the lift.
//
// Replaces the single `std::string& error` convention: the interface decoder
// and translator can emit several warnings plus (at most) one fatal error, and
// the caller renders them all at once. `hasError()` is the success predicate.
#include <string>
#include <vector>

namespace airlift {

class Diagnostics {
public:
  enum class Level { Warning, Error };
  struct Message {
    Level level;
    std::string text;
  };

  void error(std::string text) {
    messages_.push_back({Level::Error, std::move(text)});
    hasError_ = true;
  }
  void warn(std::string text) {
    messages_.push_back({Level::Warning, std::move(text)});
  }

  bool hasError() const { return hasError_; }
  const std::vector<Message> &messages() const { return messages_; }

  // Render every message, one per line (level-prefixed).
  std::string str() const {
    std::string out;
    for (const Message &m : messages_) {
      out += (m.level == Level::Error ? "error: " : "warning: ");
      out += m.text;
      out += '\n';
    }
    return out;
  }

private:
  std::vector<Message> messages_;
  bool hasError_ = false;
};

} // namespace airlift
