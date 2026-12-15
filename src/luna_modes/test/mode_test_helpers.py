"""Shared pieces of the luna_modes launch tests: a test node that watches /robot/mode."""

import time

from luna_interfaces.msg import MechanismTelemetry, RobotMode
from luna_interfaces.srv import RequestMode
import rclpy
from rclpy.qos import DurabilityPolicy, QoSProfile, ReliabilityPolicy

# The QoS the interface table gives /robot/mode and /mechanism/telemetry.
LATCHED = QoSProfile(
    depth=1,
    reliability=ReliabilityPolicy.RELIABLE,
    durability=DurabilityPolicy.TRANSIENT_LOCAL,
)


class ModeWatcher:
    """A test node that records every /robot/mode message with its arrival time."""

    def __init__(self, name):
        self.node = rclpy.create_node(name)
        # (arrival on time.monotonic(), RobotMode), in arrival order.
        self.modes = []
        self.node.create_subscription(
            RobotMode, '/robot/mode',
            lambda message: self.modes.append((time.monotonic(), message)), LATCHED)
        self.request_mode = self.node.create_client(RequestMode, '/robot/request_mode')
        self.telemetry = self.node.create_publisher(
            MechanismTelemetry, '/mechanism/telemetry', LATCHED)

    def destroy(self):
        self.node.destroy_node()

    def spin_until(self, condition, timeout):
        """Spin until condition() is true or timeout seconds pass; return condition()."""
        deadline = time.monotonic() + timeout
        while not condition() and time.monotonic() < deadline:
            rclpy.spin_once(self.node, timeout_sec=0.01)
        return condition()

    def state(self):
        """Return the state in the latest /robot/mode, or None before the first."""
        return self.modes[-1][1].state if self.modes else None

    def stand_in_mechanism(self, excavator_stowed=True, hatch_closed=True):
        """Publish the mechanism telemetry the entry guards read, as a stub would."""
        message = MechanismTelemetry()
        message.excavator_stowed = excavator_stowed
        message.hatch_closed = hatch_closed
        self.telemetry.publish(message)
        # Transient local delivers it once mode_manager's subscription matches.
        assert self.spin_until(lambda: self.telemetry.get_subscription_count() > 0, 10.0)

    def call(self, client, request, timeout=5.0):
        """Call a service and return its response."""
        assert client.wait_for_service(timeout_sec=timeout), f'{client.srv_name} not found'
        future = client.call_async(request)
        assert self.spin_until(future.done, timeout), f'{client.srv_name} did not answer'
        return future.result()

    def request(self, state, source=RobotMode.SOURCE_NONE, task=RobotMode.TASK_NONE):
        """Call /robot/request_mode and return its response."""
        request = RequestMode.Request()
        request.state = state
        request.source = source
        request.task = task
        return self.call(self.request_mode, request)
