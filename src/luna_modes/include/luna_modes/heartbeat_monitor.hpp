// Decides whether the operator link is up, from when the operator heartbeats arrived.
//
// A heartbeat's age is measured from when it arrived on the robot, on std::chrono's
// steady_clock, which only ever counts forward. The heartbeat's own stamp is never used:
// it comes from the operator laptop's clock, which may not match the robot's, and the
// system time can jump when it is set. Neither can trip the timeout or hide a lost link.
// Operating modes design, section 4, link_timeout.

#ifndef LUNA_MODES__HEARTBEAT_MONITOR_HPP_
#define LUNA_MODES__HEARTBEAT_MONITOR_HPP_

#include <chrono>
#include <optional>

namespace luna_modes
{

class HeartbeatMonitor
{
public:
  using Clock = std::chrono::steady_clock;

  // link_timeout: how old the last heartbeat may get before the link counts as lost.
  explicit HeartbeatMonitor(Clock::duration link_timeout);

  // Call with Clock::now() each time a heartbeat arrives.
  void heartbeat_arrived(Clock::time_point arrival);

  // True if a heartbeat arrived less than link_timeout before now. False before the first
  // heartbeat, since no link has been seen yet.
  bool link_ok(Clock::time_point now) const;

private:
  Clock::duration link_timeout_;
  std::optional<Clock::time_point> last_arrival_;
};

}  // namespace luna_modes

#endif  // LUNA_MODES__HEARTBEAT_MONITOR_HPP_
