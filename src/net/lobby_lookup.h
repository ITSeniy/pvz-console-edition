#pragma once

#include "net/nat_traversal.h"

#include <chrono>
#include <future>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace pvz::net {

// One outstanding lookup per dialog. The worker only owns copied inputs and a
// probe socket that transfers to the host on success. Session startup and all UI state stay on the caller.
class LobbyLookup {
 public:
  struct Result {
    Endpoint endpoint{};
    std::string error;
    UdpSocket probe{};
  };

  bool Pending() const { return result_.valid(); }
  bool Cancelled() const { return worker_.get_stop_token().stop_requested(); }
  void Cancel() { worker_.request_stop(); }

  bool Start(std::string address, std::optional<uint16_t> probe_port = {}) {
    if (Pending()) return false;
    std::promise<Result> promise;
    auto future = promise.get_future();
    worker_ = std::jthread([address = std::move(address), probe_port,
                            promise = std::move(promise)](std::stop_token stop) mutable {
      try {
        promise.set_value_at_thread_exit(Resolve(address, probe_port, stop));
      } catch (...) {
        promise.set_exception_at_thread_exit(std::current_exception());
      }
    });
    result_ = std::move(future);
    return true;
  }

  std::optional<Result> Poll() {
    if (!Pending() || result_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
      return std::nullopt;
    // Cancel also discards a completed lookup that the UI has yet to consume.
    if (Cancelled()) {
      result_ = {};
      return std::nullopt;
    }
    try {
      return result_.get();
    } catch (const std::exception& e) {
      return Result{{}, e.what()};
    }
  }

 private:
  static Result Resolve(const std::string& address, std::optional<uint16_t> probe_port,
                        std::stop_token stop) {
    const auto endpoint = ResolveEndpoint(address);
    if (!endpoint) return {{}, "Cannot resolve endpoint. Use hostname:port or ip:port."};
    if (!probe_port || stop.stop_requested()) return {*endpoint, {}};
    UdpSocket probe;
    std::string error;
    if (!probe.Bind(*probe_port, &error)) return {{}, "Bind failed: " + error};
    const auto result = StunQuery(probe, *endpoint, 1500, 2, stop);
    if (!result.ok) return {{}, "STUN failed: " + result.error};
    return {result.mapped, {}, std::move(probe)};
  }

  std::future<Result> result_;
  std::jthread worker_;
};

}  // namespace pvz::net
