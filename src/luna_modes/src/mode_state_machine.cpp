#include "luna_modes/mode_state_machine.hpp"

#include <string>

namespace luna_modes
{

namespace
{

bool is_operator_source(uint8_t source)
{
  return source == RobotMode::SOURCE_TELEOP || source == RobotMode::SOURCE_AUTO;
}

Decision accept(const std::string & reason)
{
  return {true, reason};
}

Decision refuse(const std::string & reason)
{
  return {false, reason};
}

}  // namespace

std::string entry_guard_refusal(uint8_t task, uint8_t source, const Conditions & conditions)
{
  // Telemetry that has not arrived counts as a failed guard sensor: refuse, so a missing
  // signal can never let the robot into a mode it guards.
  const auto require_stowed = [&]() -> std::string {
      if (!conditions.excavator_stowed.has_value()) {
        return "no mechanism telemetry, so the excavator is not known to be stowed";
      }
      return *conditions.excavator_stowed ? "" : "excavator not stowed";
    };
  const auto require_hatch_closed = [&]() -> std::string {
      if (!conditions.hatch_closed.has_value()) {
        return "no mechanism telemetry, so the hatch is not known to be closed";
      }
      return *conditions.hatch_closed ? "" : "hatch not closed";
    };

  switch (task) {
    case RobotMode::TASK_TRAVEL: {
        const std::string stowed = require_stowed();
        return stowed.empty() ? require_hatch_closed() : stowed;
      }
    case RobotMode::TASK_EXCAVATE:
      return require_hatch_closed();
    case RobotMode::TASK_DUMP:
      return require_stowed();
    case RobotMode::TASK_SERVICE:
      if (!conditions.allow_service) {
        return "SERVICE is off: the allow_service parameter is false";
      }
      return source == RobotMode::SOURCE_TELEOP ? "" : "SERVICE is TELEOP only";
    default:
      return "unknown task mode " + std::to_string(task);
  }
}

void ModeStateMachine::self_test_passed()
{
  if (state_ == RobotMode::STATE_BOOT) {
    enter(RobotMode::STATE_DISABLED, RobotMode::SOURCE_NONE, RobotMode::TASK_NONE,
      "self-test passed");
  }
}

void ModeStateMachine::self_test_failed(const std::string & why)
{
  if (state_ == RobotMode::STATE_BOOT) {
    enter(RobotMode::STATE_FAULT, RobotMode::SOURCE_NONE, RobotMode::TASK_NONE,
      "self-test failed: " + why);
  }
}

void ModeStateMachine::link_lost()
{
  if (state_ == RobotMode::STATE_ENABLED) {
    enter(RobotMode::STATE_DISABLED, RobotMode::SOURCE_NONE, RobotMode::TASK_NONE, "link lost");
  }
}

void ModeStateMachine::fault(const std::string & why)
{
  if (state_ == RobotMode::STATE_DISABLED || state_ == RobotMode::STATE_ENABLED) {
    enter(RobotMode::STATE_FAULT, RobotMode::SOURCE_NONE, RobotMode::TASK_NONE, why);
  }
}

Decision ModeStateMachine::request_mode(
  uint8_t state, uint8_t source, uint8_t task, const Conditions & conditions)
{
  if (state == RobotMode::STATE_DISABLED) {
    switch (state_) {
      case RobotMode::STATE_ENABLED:
        enter(RobotMode::STATE_DISABLED, RobotMode::SOURCE_NONE, RobotMode::TASK_NONE,
          "disabled by the operator");
        return accept(reason_);
      case RobotMode::STATE_DISABLED:
        return accept("already disabled");
      case RobotMode::STATE_FAULT:
        // DISABLED while in FAULT is the clear request, the first of R4's two actions.
        if (!conditions.active_fault.empty()) {
          return refuse("the fault is still there: " + conditions.active_fault);
        }
        enter(RobotMode::STATE_DISABLED, RobotMode::SOURCE_NONE, RobotMode::TASK_NONE,
          "fault cleared by the operator");
        return accept(reason_);
      default:
        return refuse("still booting; the actuators are already disabled");
    }
  }

  if (state != RobotMode::STATE_ENABLED) {
    return refuse("only ENABLED or DISABLED can be requested");
  }
  if (!is_operator_source(source)) {
    return refuse("an enable request needs the source TELEOP or AUTO");
  }

  switch (state_) {
    case RobotMode::STATE_BOOT:
      return refuse("still booting");
    case RobotMode::STATE_FAULT:
      // R4: clearing the fault and enabling are two separate operator actions.
      return refuse("in FAULT: clear the fault first, then enable");
    case RobotMode::STATE_DISABLED: {
        if (!conditions.link_ok) {
          return refuse("no operator heartbeat");
        }
        const std::string refusal = entry_guard_refusal(task, source, conditions);
        if (!refusal.empty()) {
          return refuse(refusal);
        }
        enter(RobotMode::STATE_ENABLED, source, task, "enabled by the operator");
        return accept(reason_);
      }
    default:
      break;
  }

  // Already ENABLED: switch the source, the task mode, or both, without stopping (R8). A
  // new task mode must pass its entry guard. Staying in SERVICE must pass its guard too,
  // because SERVICE is TELEOP only and the request may switch to AUTO.
  if (task != task_ || task == RobotMode::TASK_SERVICE) {
    const std::string refusal = entry_guard_refusal(task, source, conditions);
    if (!refusal.empty()) {
      return refuse(refusal);
    }
  }
  std::string reason = "switched by the operator";
  // Guidebook 16.1.5: excavation tools leave the regolith before remote control resumes.
  // Warn, but never refuse: the operator must always be able to take control.
  if (source_ == RobotMode::SOURCE_AUTO && source == RobotMode::SOURCE_TELEOP &&
    task == RobotMode::TASK_EXCAVATE && conditions.excavator_stowed != true)
  {
    reason += "; warning: the excavator is not stowed, so it may still be in the regolith";
  }
  enter(RobotMode::STATE_ENABLED, source, task, reason);
  return accept(reason_);
}

Decision ModeStateMachine::request_task(uint8_t task, const Conditions & conditions)
{
  if (state_ != RobotMode::STATE_ENABLED || source_ != RobotMode::SOURCE_AUTO) {
    return refuse("the task sequencer can change the task mode only while ENABLED in AUTO");
  }
  if (task != RobotMode::TASK_TRAVEL && task != RobotMode::TASK_EXCAVATE &&
    task != RobotMode::TASK_DUMP)
  {
    return refuse("the task sequencer can request only TRAVEL, EXCAVATE, or DUMP");
  }
  if (task == task_) {
    return accept("already in that task mode");
  }
  const std::string refusal = entry_guard_refusal(task, source_, conditions);
  if (!refusal.empty()) {
    return refuse(refusal);
  }
  enter(RobotMode::STATE_ENABLED, source_, task, "task mode set by the task sequencer");
  return accept(reason_);
}

void ModeStateMachine::enter(
  uint8_t state, uint8_t source, uint8_t task, const std::string & reason)
{
  state_ = state;
  source_ = source;
  task_ = task;
  reason_ = reason;
}

}  // namespace luna_modes
