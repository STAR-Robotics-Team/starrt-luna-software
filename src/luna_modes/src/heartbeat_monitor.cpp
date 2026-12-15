#include "luna_modes/heartbeat_monitor.hpp"

namespace luna_modes
{

HeartbeatMonitor::HeartbeatMonitor(Clock::duration link_timeout)
: link_timeout_(link_timeout)
{
}

void HeartbeatMonitor::heartbeat_arrived(Clock::time_point arrival)
{
  last_arrival_ = arrival;
}

bool HeartbeatMonitor::link_ok(Clock::time_point now) const
{
  return last_arrival_.has_value() && now - *last_arrival_ < link_timeout_;
}

}  // namespace luna_modes
