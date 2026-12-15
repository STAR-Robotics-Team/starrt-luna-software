"""
Launch test: link loss disables the robot (operating modes R3, deliverable 1.8).

Starts mode_manager and the stub heartbeat_publisher, enables the robot, then freezes
heartbeat_publisher, as Ctrl+Z would. The robot must publish DISABLED, with the reason
"link lost", within link_timeout plus 100 ms of the last heartbeat arriving.
"""

import os
import signal
import sys
import time
import unittest

import launch
import launch_ros.actions
import launch_testing.actions
import launch_testing.asserts
from luna_interfaces.msg import RobotMode
import pytest
import rclpy
from rclpy.qos import QoSProfile, ReliabilityPolicy
from std_msgs.msg import Header

sys.path.insert(0, os.path.dirname(__file__))
from mode_test_helpers import ModeWatcher  # noqa: E402, I100

# The default link_timeout, in seconds (operating modes design, section 4).
LINK_TIMEOUT = 0.5
# R3's allowance on top of link_timeout.
R3_MARGIN = 0.1


@pytest.mark.launch_test
def generate_test_description():
    mode_manager = launch_ros.actions.Node(
        package='luna_modes', executable='mode_manager',
        parameters=[{'link_timeout': LINK_TIMEOUT}])
    heartbeat = launch_ros.actions.Node(
        package='luna_teleop', executable='heartbeat_publisher')
    return (
        launch.LaunchDescription([
            mode_manager, heartbeat, launch_testing.actions.ReadyToTest()]),
        {'mode_manager': mode_manager, 'heartbeat': heartbeat},
    )


class TestLinkLoss(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        rclpy.init()

    @classmethod
    def tearDownClass(cls):
        rclpy.shutdown()

    def setUp(self):
        self.watcher = ModeWatcher('link_loss_test')
        # Arrival times of the heartbeats this test also hears.
        self.heartbeats = []
        self.watcher.node.create_subscription(
            Header, '/operator/heartbeat',
            lambda _: self.heartbeats.append(time.monotonic()),
            QoSProfile(depth=1, reliability=ReliabilityPolicy.BEST_EFFORT))

    def tearDown(self):
        self.watcher.destroy()

    def test_link_loss_disables(self, heartbeat):
        watcher = self.watcher
        self.assertTrue(
            watcher.spin_until(lambda: watcher.state() == RobotMode.STATE_DISABLED, 10.0),
            f'never DISABLED; last state {watcher.state()}')
        watcher.stand_in_mechanism()
        watcher.spin_until(lambda: False, 0.5)
        self.assertTrue(self.heartbeats, 'heard no heartbeat from heartbeat_publisher')

        enabled = watcher.request(
            RobotMode.STATE_ENABLED, RobotMode.SOURCE_TELEOP, RobotMode.TASK_TRAVEL)
        self.assertTrue(enabled.accepted, enabled.reason)
        self.assertTrue(
            watcher.spin_until(lambda: watcher.state() == RobotMode.STATE_ENABLED, 2.0))
        # Stay enabled for a while first: with heartbeats arriving, the link holds.
        watcher.spin_until(lambda: watcher.state() != RobotMode.STATE_ENABLED, 1.0)
        self.assertEqual(watcher.state(), RobotMode.STATE_ENABLED, watcher.modes[-1][1].reason)

        pid = heartbeat.process_details['pid']
        os.kill(pid, signal.SIGSTOP)
        try:
            frozen = time.monotonic()
            self.assertTrue(
                watcher.spin_until(lambda: watcher.state() == RobotMode.STATE_DISABLED, 3.0),
                'still not DISABLED 3 s after the heartbeat stopped')
        finally:
            os.kill(pid, signal.SIGCONT)

        disabled_at, disabled = next(
            (when, message) for when, message in watcher.modes
            if when >= frozen and message.state == RobotMode.STATE_DISABLED)
        last_heartbeat = max(when for when in self.heartbeats if when <= frozen)
        delay = disabled_at - last_heartbeat
        print(f'DISABLED {delay * 1000:.0f} ms after the last heartbeat arrived')
        self.assertEqual(disabled.reason, 'link lost')
        # R3: within link_timeout plus 100 ms.
        self.assertLessEqual(delay, LINK_TIMEOUT + R3_MARGIN)
        # And not before link_timeout: a much earlier stop came from something else.
        self.assertGreaterEqual(delay, LINK_TIMEOUT - 0.05)


@launch_testing.post_shutdown_test()
class TestShutdown(unittest.TestCase):

    def test_exit_code(self, proc_info, mode_manager):
        launch_testing.asserts.assertExitCodes(proc_info, process=mode_manager)
