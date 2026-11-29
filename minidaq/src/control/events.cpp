// SPDX-License-Identifier: MIT
#include "minidaq/control/events.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "minidaq/control/audit.hpp"

namespace minidaq::control {

namespace {
constexpr std::array<std::string_view, event_kinds> kind_names{"state", "fault", "integrity",
                                                               "node", "audit"};
}  // namespace

std::string_view to_string(EventKind k) noexcept {
  return kind_names.at(static_cast<std::size_t>(k));
}

std::optional<EventKind> event_kind(std::string_view name) noexcept {
  for (std::size_t i = 0; i < kind_names.size(); ++i) {
    if (kind_names[i] == name) {
      return static_cast<EventKind>(i);
    }
  }
  return std::nullopt;
}

std::vector<Event> Subscription::take() {
  const std::lock_guard lock{mu_};
  std::vector<Event> out;
  out.reserve(queue_.size() + 1);
  if (pending_lost_ > 0) {
    out.push_back(Event{last_lost_seq_, "events_lost", utc_now_iso8601(),
                        nlohmann::json{{"count", pending_lost_}, {"last_seq", last_lost_seq_}}});
    pending_lost_ = 0;
  }
  for (auto& e : queue_) {
    out.push_back(std::move(e));
  }
  queue_.clear();
  return out;
}

std::uint64_t Subscription::lost() const {
  const std::lock_guard lock{mu_};
  return lost_total_;
}

EventBus::Subscribed EventBus::subscribe(const std::vector<EventKind>& kinds,
                                         std::function<void()> wake) {
  auto s = std::make_shared<Subscription>();
  for (const EventKind k : kinds) {
    s->kinds_ |= Subscription::bit(k);
  }
  s->wake_ = std::move(wake);
  const std::lock_guard lock{mu_};
  subs_.push_back(s);
  return Subscribed{std::move(s), seq_};
}

// [snippet:publish]
std::uint64_t EventBus::publish(EventKind kind, nlohmann::json body) {
  std::vector<std::shared_ptr<Subscription>> to_wake;
  std::uint64_t number = 0;
  {
    const std::lock_guard lock{mu_};
    number = ++seq_;
    const Event e{number, std::string{to_string(kind)}, utc_now_iso8601(), std::move(body)};
    std::erase_if(subs_, [](const std::weak_ptr<Subscription>& w) { return w.expired(); });
    for (const auto& w : subs_) {
      auto s = w.lock();
      if (!s || !s->wants(kind)) {
        continue;
      }
      {
        const std::lock_guard q{s->mu_};
        if (s->queue_.size() >= subscription_capacity) {
          // Never wait for a reader: what it has not taken is lost, and it is told so.
          s->pending_lost_ += s->queue_.size();
          s->lost_total_ += s->queue_.size();
          s->last_lost_seq_ = s->queue_.back().seq;
          s->queue_.clear();
        }
        s->queue_.push_back(e);
      }
      to_wake.push_back(std::move(s));
    }
  }
  for (const auto& s : to_wake) {  // after the bus's lock: a wake only signals
    if (s->wake_) {
      s->wake_();
    }
  }
  return number;
}
// [/snippet:publish]

std::uint64_t EventBus::seq() const {
  const std::lock_guard lock{mu_};
  return seq_;
}

std::size_t EventBus::subscriptions() const {
  const std::lock_guard lock{mu_};
  return static_cast<std::size_t>(std::ranges::count_if(
      subs_, [](const std::weak_ptr<Subscription>& w) { return !w.expired(); }));
}

}  // namespace minidaq::control
