// The robot's mode as a plain C++ class, with no ROS inside: the robot state, the control
// source, and the task mode, and every rule for changing them. The mode_manager node feeds
// it events (a request, a lost link, a fault) and publishes what it says.
//
// Keeping the rules out of the node means a unit test can drive every transition in a few
// microseconds, without starting ROS. Operating modes design, section 1, "The modes".
//
// The states, sources, and task modes are the RobotMode message's constants, so the class
// and the message can never disagree about what a number means.

#ifndef LUNA_MODES__MODE_STATE_MACHINE_HPP_
#define LUNA_MODES__MODE_STATE_MACHINE_HPP_

#include <cstdint>
#include <optional>
#include <string>

#include "luna_interfaces/msg/robot_mode.hpp"

namespace luna_modes
{

using RobotMode = luna_interfaces::msg::RobotMode;

// What the rest of the robot looks like when a request arrives. The node fills it in from
// its subscriptions and parameters.
struct Conditions
{
  // From /mechanism/telemetry. Empty (std::nullopt) until the first message arrives, and
  // then the modes these signals guard are refused (operating modes, section 7).
  std::optional<bool> excavator_stowed;
  std::optional<bool> hatch_closed;
  // The allow_service parameter. False at competition.
  bool allow_service = false;
  // True while operator heartbeats are arriving (HeartbeatMonitor).
  bool link_ok = false;
  // Why the robot is in FAULT, if that cause is still there; empty once it is gone.
  // A fault can be cleared only while this is empty.
  std::string active_fault;
};

// The answer to a request: whether it was accepted, and why or why not. These two fields
// go straight into the RequestMode and RequestTask responses.
struct Decision
{
  bool accepted;
  std::string reason;
};

// Returns why the task mode's entry guard refuses entry, or an empty string if it holds.
// Operating modes design, section 1, the entry guard table.
std::string entry_guard_refusal(uint8_t task, uint8_t source, const Conditions & conditions);

class ModeStateMachine
{
public:
  uint8_t state() const {return state_;}
  uint8_t source() const {return source_;}
  uint8_t task() const {return task_;}
  const std::string & reason() const {return reason_;}

  // BOOT to DISABLED. Ignored in any other state.
  void self_test_passed();
  // BOOT to FAULT. Ignored in any other state.
  void self_test_failed(const std::string & why);
  // ENABLED to DISABLED, with the reason "link lost". Ignored in any other state.
  void link_lost();
  // DISABLED or ENABLED to FAULT. Ignored in BOOT, where the self-test reports faults, and
  // in FAULT, which keeps the reason it entered with.
  void fault(const std::string & why);

  // The operator's request on /robot/request_mode: enable, switch source or task mode while
  // enabled, disable, or clear a fault (DISABLED while in FAULT).
  Decision request_mode(
    uint8_t state, uint8_t source, uint8_t task, const Conditions & conditions);
  // The task sequencer's request on /robot/request_task: change the task mode, only while
  // ENABLED in AUTO, so the sequencer can never enable the robot or take control.
  Decision request_task(uint8_t task, const Conditions & conditions);

private:
  void enter(uint8_t state, uint8_t source, uint8_t task, const std::string & reason);

  // R2: the robot starts in BOOT, and nothing moves until the operator enables it.
  uint8_t state_ = RobotMode::STATE_BOOT;
  uint8_t source_ = RobotMode::SOURCE_NONE;
  uint8_t task_ = RobotMode::TASK_NONE;
  std::string reason_ = "booting";
};

}  // namespace luna_modes

#endif  // LUNA_MODES__MODE_STATE_MACHINE_HPP_
