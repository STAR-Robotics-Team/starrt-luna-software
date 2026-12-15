// mode_manager: owns the robot state, the control source, and the task mode, and publishes
// them on /robot/mode, which every actuator node obeys. Operating modes design, deliverable
// 1.8.
//
// It runs the boot self-test, watches the operator heartbeat and /diagnostics, and accepts
// or refuses the operator's and the task sequencer's mode requests. The rules themselves
// live in ModeStateMachine; this node only connects them to ROS.
//
// Everything here runs on one thread (rclcpp::spin), so the callbacks never run at the
// same time and need no locks.

#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "diagnostic_msgs/msg/diagnostic_array.hpp"
#include "diagnostic_msgs/msg/diagnostic_status.hpp"
#include "luna_interfaces/msg/mechanism_telemetry.hpp"
#include "luna_interfaces/msg/robot_mode.hpp"
#include "luna_interfaces/srv/request_mode.hpp"
#include "luna_interfaces/srv/request_task.hpp"
#include "luna_modes/diagnostic_faults.hpp"
#include "luna_modes/heartbeat_monitor.hpp"
#include "luna_modes/mode_state_machine.hpp"
#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/header.hpp"

namespace luna_modes
{

using namespace std::chrono_literals;
using diagnostic_msgs::msg::DiagnosticArray;
using diagnostic_msgs::msg::DiagnosticStatus;
using luna_interfaces::msg::MechanismTelemetry;
using luna_interfaces::srv::RequestMode;
using luna_interfaces::srv::RequestTask;

// How often to check the heartbeat's age. R3 allows link_timeout plus 100 ms from the last
// heartbeat to zero output; checking every 20 ms spends at most 20 ms of that 100 ms.
constexpr auto kCheckPeriod = 20ms;
// /robot/mode goes out at 10 Hz, and at once on every change. The mode gates act as
// DISABLED if none arrives for mode_timeout, 0.3 s, which is three missed messages.
constexpr auto kPublishPeriod = 100ms;

double positive_seconds(rclcpp::Node & node, const std::string & name, double default_value)
{
  const double value = node.declare_parameter(name, default_value);
  if (!std::isfinite(value) || value <= 0.0) {
    throw std::invalid_argument(name + " must be a positive number of seconds");
  }
  return value;
}

class ModeManager : public rclcpp::Node
{
public:
  explicit ModeManager(const rclcpp::NodeOptions & options = rclcpp::NodeOptions())
  : Node("mode_manager", options),
    heartbeat_(std::chrono::duration_cast<HeartbeatMonitor::Clock::duration>(
        std::chrono::duration<double>(positive_seconds(*this, "link_timeout", 0.5)))),
    allow_service_(declare_parameter("allow_service", false)),
    expected_can_devices_(
      declare_parameter("expected_can_devices", std::vector<std::string> {}))
  {
    // Reliable and transient local, depth 1: every node, including one that starts late,
    // gets the current mode at once.
    mode_publisher_ = create_publisher<RobotMode>(
      "/robot/mode", rclcpp::QoS(1).reliable().transient_local());

    // Best effort, depth 1, as the frontend publishes it: a late heartbeat is useless.
    heartbeat_subscription_ = create_subscription<std_msgs::msg::Header>(
      "/operator/heartbeat", rclcpp::QoS(1).best_effort(),
      [this](std_msgs::msg::Header::ConstSharedPtr) {
        // Only the arrival time counts, never the stamp (see HeartbeatMonitor).
        heartbeat_.heartbeat_arrived(HeartbeatMonitor::Clock::now());
      });

    diagnostics_subscription_ = create_subscription<DiagnosticArray>(
      "/diagnostics", rclcpp::QoS(10).reliable(),
      [this](DiagnosticArray::ConstSharedPtr message) {on_diagnostics(*message);});

    telemetry_subscription_ = create_subscription<MechanismTelemetry>(
      "/mechanism/telemetry", rclcpp::QoS(1).reliable().transient_local(),
      [this](MechanismTelemetry::ConstSharedPtr message) {
        excavator_stowed_ = message->excavator_stowed;
        hatch_closed_ = message->hatch_closed;
      });

    request_mode_service_ = create_service<RequestMode>(
      "/robot/request_mode",
      [this](
        RequestMode::Request::ConstSharedPtr request,
        RequestMode::Response::SharedPtr response) {
        const auto before = snapshot();
        const Decision decision = machine_.request_mode(
          request->state, request->source, request->task, conditions());
        respond("request_mode", decision, response->accepted, response->reason);
        publish_if_changed(before);
      });

    request_task_service_ = create_service<RequestTask>(
      "/robot/request_task",
      [this](
        RequestTask::Request::ConstSharedPtr request,
        RequestTask::Response::SharedPtr response) {
        const auto before = snapshot();
        const Decision decision = machine_.request_task(request->task, conditions());
        respond("request_task", decision, response->accepted, response->reason);
        publish_if_changed(before);
      });

    // Wall timers run on the steady clock, so a change to the system time cannot stall them.
    check_timer_ = create_wall_timer(kCheckPeriod, [this]() {check();});
    publish_timer_ = create_wall_timer(kPublishPeriod, [this]() {publish();});

    since_ = now();
    publish();
  }

private:
  // The parts of the mode a change is judged by.
  struct Snapshot
  {
    uint8_t state;
    uint8_t source;
    uint8_t task;
    std::string reason;
  };

  Snapshot snapshot() const
  {
    return {machine_.state(), machine_.source(), machine_.task(), machine_.reason()};
  }

  Conditions conditions() const
  {
    Conditions conditions;
    conditions.excavator_stowed = excavator_stowed_;
    conditions.hatch_closed = hatch_closed_;
    conditions.allow_service = allow_service_;
    conditions.link_ok = heartbeat_.link_ok(HeartbeatMonitor::Clock::now());
    conditions.active_fault = active_fault();
    return conditions;
  }

  // Why the robot must stay in FAULT, or an empty string if nothing keeps it there.
  std::string active_fault() const
  {
    if (!self_test_blocker_.empty()) {
      return self_test_blocker_;
    }
    return diagnostic_faults_.active();
  }

  // Runs every kCheckPeriod: the boot self-test, then the link check.
  void check()
  {
    const auto before = snapshot();
    if (machine_.state() == RobotMode::STATE_BOOT) {
      run_self_test();
    }
    if (!heartbeat_.link_ok(HeartbeatMonitor::Clock::now())) {
      machine_.link_lost();
    }
    publish_if_changed(before);
  }

  // On stubs the self-test has nothing to check but /diagnostics. Checking that each
  // expected CAN device answers is not built yet, so a non-empty expected_can_devices fails
  // the self-test, rather than passing a check that never ran.
  void run_self_test()
  {
    if (!expected_can_devices_.empty()) {
      self_test_blocker_ =
        "checking expected_can_devices is not built yet; leave it empty on stubs";
    }
    const std::string fault = active_fault();
    if (fault.empty()) {
      machine_.self_test_passed();
    } else {
      machine_.self_test_failed(fault);
    }
  }

  void on_diagnostics(const DiagnosticArray & message)
  {
    for (const DiagnosticStatus & status : message.status) {
      diagnostic_faults_.update(
        status.name, status.level == DiagnosticStatus::ERROR, status.message);
    }
    const std::string fault = diagnostic_faults_.active();
    if (!fault.empty()) {
      const auto before = snapshot();
      machine_.fault(fault);
      publish_if_changed(before);
    }
  }

  void respond(
    const char * service, const Decision & decision, bool & accepted, std::string & reason)
  {
    accepted = decision.accepted;
    reason = decision.reason;
    if (decision.accepted) {
      RCLCPP_INFO(get_logger(), "%s accepted: %s", service, decision.reason.c_str());
    } else {
      RCLCPP_WARN(get_logger(), "%s refused: %s", service, decision.reason.c_str());
    }
  }

  void publish_if_changed(const Snapshot & before)
  {
    const Snapshot after = snapshot();
    if (after.state != before.state) {
      since_ = now();
    }
    if (after.state != before.state || after.source != before.source ||
      after.task != before.task || after.reason != before.reason)
    {
      RCLCPP_INFO(
        get_logger(), "mode: state %u, source %u, task %u (%s)", after.state, after.source,
        after.task, after.reason.c_str());
      publish();
    }
  }

  void publish()
  {
    RobotMode message;
    message.state = machine_.state();
    message.source = machine_.source();
    message.task = machine_.task();
    message.reason = machine_.reason();
    message.since = since_;
    mode_publisher_->publish(message);
  }

  ModeStateMachine machine_;
  HeartbeatMonitor heartbeat_;
  DiagnosticFaults diagnostic_faults_;
  const bool allow_service_;
  const std::vector<std::string> expected_can_devices_;
  std::string self_test_blocker_;
  std::optional<bool> excavator_stowed_;
  std::optional<bool> hatch_closed_;
  rclcpp::Time since_;

  rclcpp::Publisher<RobotMode>::SharedPtr mode_publisher_;
  rclcpp::Subscription<std_msgs::msg::Header>::SharedPtr heartbeat_subscription_;
  rclcpp::Subscription<DiagnosticArray>::SharedPtr diagnostics_subscription_;
  rclcpp::Subscription<MechanismTelemetry>::SharedPtr telemetry_subscription_;
  rclcpp::Service<RequestMode>::SharedPtr request_mode_service_;
  rclcpp::Service<RequestTask>::SharedPtr request_task_service_;
  rclcpp::TimerBase::SharedPtr check_timer_;
  rclcpp::TimerBase::SharedPtr publish_timer_;
};

}  // namespace luna_modes

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<luna_modes::ModeManager>());
  rclcpp::shutdown();
  return 0;
}
