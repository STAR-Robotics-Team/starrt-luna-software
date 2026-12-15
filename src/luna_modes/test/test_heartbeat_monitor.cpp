// Unit tests for HeartbeatMonitor: the link is up just under link_timeout after the last
// heartbeat arrived, and lost just over it. The times are made up, so the tests run
// instantly and never depend on how busy the computer is.

#include <gtest/gtest.h>

#include <chrono>

#include "luna_modes/heartbeat_monitor.hpp"

using luna_modes::HeartbeatMonitor;
using namespace std::chrono_literals;

namespace
{

// Any fixed point on the steady clock will do; the monitor only compares differences.
const HeartbeatMonitor::Clock::time_point kStart{100s};

}  // namespace

TEST(HeartbeatMonitor, NoLinkBeforeTheFirstHeartbeat)
{
  const HeartbeatMonitor monitor(500ms);
  EXPECT_FALSE(monitor.link_ok(kStart));
}

TEST(HeartbeatMonitor, LinkUpJustUnderTheTimeout)
{
  HeartbeatMonitor monitor(500ms);
  monitor.heartbeat_arrived(kStart);
  EXPECT_TRUE(monitor.link_ok(kStart));
  EXPECT_TRUE(monitor.link_ok(kStart + 499ms));
}

TEST(HeartbeatMonitor, LinkLostAtAndJustOverTheTimeout)
{
  HeartbeatMonitor monitor(500ms);
  monitor.heartbeat_arrived(kStart);
  EXPECT_FALSE(monitor.link_ok(kStart + 500ms));
  EXPECT_FALSE(monitor.link_ok(kStart + 501ms));
}

TEST(HeartbeatMonitor, EachHeartbeatRestartsTheTimeout)
{
  HeartbeatMonitor monitor(500ms);
  monitor.heartbeat_arrived(kStart);
  monitor.heartbeat_arrived(kStart + 400ms);
  EXPECT_TRUE(monitor.link_ok(kStart + 899ms));
  EXPECT_FALSE(monitor.link_ok(kStart + 901ms));
}

TEST(HeartbeatMonitor, AHeartbeatAfterLossBringsTheLinkBack)
{
  HeartbeatMonitor monitor(500ms);
  monitor.heartbeat_arrived(kStart);
  ASSERT_FALSE(monitor.link_ok(kStart + 2s));
  monitor.heartbeat_arrived(kStart + 2s);
  EXPECT_TRUE(monitor.link_ok(kStart + 2s + 100ms));
}
