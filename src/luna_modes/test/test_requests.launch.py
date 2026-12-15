"""
Launch test: mode_manager publishes /robot/mode and serves mode requests (1.8).

Starts mode_manager and the stub heartbeat_publisher, then talks to mode_manager over ROS
the way the operator frontend and the task sequencer will.
"""

import os
import sys
import time
import unittest

import launch
import launch_ros.actions
import launch_testing.actions
import launch_testing.asserts
from luna_interfaces.msg import RobotMode
from luna_interfaces.srv import RequestTask
import pytest
import rclpy

sys.path.insert(0, os.path.dirname(__file__))
from mode_test_helpers import ModeWatcher  # noqa: E402, I100


@pytest.mark.launch_test
def generate_test_description():
    mode_manager = launch_ros.actions.Node(package='luna_modes', executable='mode_manager')
    heartbeat = launch_ros.actions.Node(
        package='luna_teleop', executable='heartbeat_publisher')
    return (
        launch.LaunchDescription([
            mode_manager, heartbeat, launch_testing.actions.ReadyToTest()]),
        {'mode_manager': mode_manager},
    )


class TestRequests(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        rclpy.init()

    @classmethod
    def tearDownClass(cls):
        rclpy.shutdown()

    def setUp(self):
        self.watcher = ModeWatcher('requests_test')

    def tearDown(self):
        self.watcher.destroy()

    def test_requests(self):
        watcher = self.watcher

        # R2: the robot boots to DISABLED and stays there.
        self.assertTrue(
            watcher.spin_until(lambda: watcher.state() == RobotMode.STATE_DISABLED, 10.0),
            f'never DISABLED; last state {watcher.state()}')

        # /robot/mode repeats at 10 Hz while nothing changes. Over 2 s, expect about 20.
        count_before = len(watcher.modes)
        watcher.spin_until(lambda: False, 2.0)
        repeats = len(watcher.modes) - count_before
        self.assertGreaterEqual(repeats, 18)
        self.assertLessEqual(repeats, 22)

        # The entry guard refuses TRAVEL until the mechanism's telemetry arrives.
        refused = watcher.request(
            RobotMode.STATE_ENABLED, RobotMode.SOURCE_TELEOP, RobotMode.TASK_TRAVEL)
        self.assertFalse(refused.accepted)
        self.assertIn('no mechanism telemetry', refused.reason)
        self.assertEqual(watcher.state(), RobotMode.STATE_DISABLED)

        watcher.stand_in_mechanism()
        # Give the transient local message time to arrive after the match.
        watcher.spin_until(lambda: False, 0.5)
        enabled = watcher.request(
            RobotMode.STATE_ENABLED, RobotMode.SOURCE_TELEOP, RobotMode.TASK_TRAVEL)
        self.assertTrue(enabled.accepted, enabled.reason)
        self.assertTrue(
            watcher.spin_until(lambda: watcher.state() == RobotMode.STATE_ENABLED, 2.0))
        latest = watcher.modes[-1][1]
        self.assertEqual(latest.source, RobotMode.SOURCE_TELEOP)
        self.assertEqual(latest.task, RobotMode.TASK_TRAVEL)

        # The task sequencer is refused in TELEOP.
        sequencer = watcher.node.create_client(RequestTask, '/robot/request_task')
        task_request = RequestTask.Request()
        task_request.task = RobotMode.TASK_EXCAVATE
        self.assertFalse(watcher.call(sequencer, task_request).accepted)

        # R8: switch to AUTO without stopping; then the sequencer may change the task mode.
        to_auto = watcher.request(
            RobotMode.STATE_ENABLED, RobotMode.SOURCE_AUTO, RobotMode.TASK_TRAVEL)
        self.assertTrue(to_auto.accepted, to_auto.reason)
        task_response = watcher.call(sequencer, task_request)
        self.assertTrue(task_response.accepted, task_response.reason)
        self.assertTrue(watcher.spin_until(
            lambda: watcher.modes[-1][1].task == RobotMode.TASK_EXCAVATE, 2.0))
        self.assertEqual(watcher.state(), RobotMode.STATE_ENABLED)

        # R9: disable. TPM-7 gives mode_manager 10 ms to accept it and publish DISABLED;
        # here it is timed end to end, through the service call, so the bound is looser.
        asked = time.monotonic()
        disabled = watcher.request(RobotMode.STATE_DISABLED)
        self.assertTrue(disabled.accepted, disabled.reason)
        self.assertTrue(
            watcher.spin_until(lambda: watcher.state() == RobotMode.STATE_DISABLED, 2.0))
        arrived = next(
            when for when, message in watcher.modes
            if when >= asked and message.state == RobotMode.STATE_DISABLED)
        self.assertLess(arrived - asked, 0.1)
        latest = watcher.modes[-1][1]
        self.assertEqual(latest.source, RobotMode.SOURCE_NONE)
        self.assertEqual(latest.task, RobotMode.TASK_NONE)
        self.assertEqual(latest.reason, 'disabled by the operator')


@launch_testing.post_shutdown_test()
class TestShutdown(unittest.TestCase):

    def test_exit_code(self, proc_info, mode_manager):
        launch_testing.asserts.assertExitCodes(proc_info, process=mode_manager)
