// Unit tests for ModeStateMachine: one test for each arrow in the operating modes design's
// state diagram, a table that checks every other event in every state changes nothing, and
// tests for the task modes, their entry guards, and the control sources.

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

#include "luna_modes/mode_state_machine.hpp"

using luna_modes::Conditions;
using luna_modes::Decision;
using luna_modes::ModeStateMachine;
using luna_modes::RobotMode;

namespace
{

// Everything an enable needs: a live link, the excavator stowed, and the hatch closed.
Conditions ready()
{
  Conditions conditions;
  conditions.excavator_stowed = true;
  conditions.hatch_closed = true;
  conditions.link_ok = true;
  return conditions;
}

Decision enable(
  ModeStateMachine & machine, uint8_t source, uint8_t task,
  const Conditions & conditions = ready())
{
  return machine.request_mode(RobotMode::STATE_ENABLED, source, task, conditions);
}

Decision disable(ModeStateMachine & machine, const Conditions & conditions = ready())
{
  return machine.request_mode(
    RobotMode::STATE_DISABLED, RobotMode::SOURCE_NONE, RobotMode::TASK_NONE, conditions);
}

// A machine already in the given state, reached through the transitions under test.
ModeStateMachine machine_in(uint8_t state)
{
  ModeStateMachine machine;
  if (state == RobotMode::STATE_BOOT) {
    return machine;
  }
  machine.self_test_passed();
  if (state == RobotMode::STATE_ENABLED) {
    enable(machine, RobotMode::SOURCE_TELEOP, RobotMode::TASK_TRAVEL);
  } else if (state == RobotMode::STATE_FAULT) {
    machine.fault("test fault");
  }
  EXPECT_EQ(machine.state(), state);
  return machine;
}

}  // namespace

// R2: the robot starts in BOOT, with no source and no task mode.
TEST(ModeStateMachine, StartsInBoot)
{
  ModeStateMachine machine;
  EXPECT_EQ(machine.state(), RobotMode::STATE_BOOT);
  EXPECT_EQ(machine.source(), RobotMode::SOURCE_NONE);
  EXPECT_EQ(machine.task(), RobotMode::TASK_NONE);
}

// The eight arrows of the state diagram, one test each.

TEST(ModeStateMachine, BootToDisabledWhenSelfTestPasses)
{
  ModeStateMachine machine;
  machine.self_test_passed();
  EXPECT_EQ(machine.state(), RobotMode::STATE_DISABLED);
  EXPECT_EQ(machine.reason(), "self-test passed");
}

TEST(ModeStateMachine, BootToFaultWhenSelfTestFails)
{
  ModeStateMachine machine;
  machine.self_test_failed("drive controller missing");
  EXPECT_EQ(machine.state(), RobotMode::STATE_FAULT);
  EXPECT_EQ(machine.reason(), "self-test failed: drive controller missing");
}

TEST(ModeStateMachine, DisabledToEnabledOnEnable)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  const Decision decision = enable(machine, RobotMode::SOURCE_AUTO, RobotMode::TASK_EXCAVATE);
  EXPECT_TRUE(decision.accepted) << decision.reason;
  EXPECT_EQ(machine.state(), RobotMode::STATE_ENABLED);
  EXPECT_EQ(machine.source(), RobotMode::SOURCE_AUTO);
  EXPECT_EQ(machine.task(), RobotMode::TASK_EXCAVATE);
}

TEST(ModeStateMachine, EnabledToDisabledOnDisable)
{
  auto machine = machine_in(RobotMode::STATE_ENABLED);
  const Decision decision = disable(machine);
  EXPECT_TRUE(decision.accepted) << decision.reason;
  EXPECT_EQ(machine.state(), RobotMode::STATE_DISABLED);
  // The source and task mode exist only while ENABLED (RobotMode's comments).
  EXPECT_EQ(machine.source(), RobotMode::SOURCE_NONE);
  EXPECT_EQ(machine.task(), RobotMode::TASK_NONE);
}

TEST(ModeStateMachine, EnabledToDisabledOnLinkLost)
{
  auto machine = machine_in(RobotMode::STATE_ENABLED);
  machine.link_lost();
  EXPECT_EQ(machine.state(), RobotMode::STATE_DISABLED);
  EXPECT_EQ(machine.reason(), "link lost");
}

TEST(ModeStateMachine, LinkLostDisablesInAutoToo)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  enable(machine, RobotMode::SOURCE_AUTO, RobotMode::TASK_TRAVEL);
  machine.link_lost();
  EXPECT_EQ(machine.state(), RobotMode::STATE_DISABLED);
}

TEST(ModeStateMachine, EnabledToFaultOnFault)
{
  auto machine = machine_in(RobotMode::STATE_ENABLED);
  machine.fault("drive gate: controller 1 missing");
  EXPECT_EQ(machine.state(), RobotMode::STATE_FAULT);
  EXPECT_EQ(machine.reason(), "drive gate: controller 1 missing");
  EXPECT_EQ(machine.source(), RobotMode::SOURCE_NONE);
  EXPECT_EQ(machine.task(), RobotMode::TASK_NONE);
}

TEST(ModeStateMachine, DisabledToFaultOnFault)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  machine.fault("drive gate: controller 1 missing");
  EXPECT_EQ(machine.state(), RobotMode::STATE_FAULT);
}

TEST(ModeStateMachine, FaultToDisabledOnClearOnceTheCauseIsGone)
{
  auto machine = machine_in(RobotMode::STATE_FAULT);
  const Decision decision = disable(machine);
  EXPECT_TRUE(decision.accepted) << decision.reason;
  EXPECT_EQ(machine.state(), RobotMode::STATE_DISABLED);
  EXPECT_EQ(machine.reason(), "fault cleared by the operator");
}

// Every event in every state. The arrows above are the only changes; everything else must
// leave the state as it was. Each row names the state after the event.

namespace
{

enum class Event { kSelfTestPasses, kSelfTestFails, kEnable, kDisable, kLinkLost, kFault };

const char * name(Event event)
{
  switch (event) {
    case Event::kSelfTestPasses: return "self-test passes";
    case Event::kSelfTestFails: return "self-test fails";
    case Event::kEnable: return "enable";
    case Event::kDisable: return "disable";
    case Event::kLinkLost: return "link lost";
    case Event::kFault: return "fault";
  }
  return "?";
}

void apply(ModeStateMachine & machine, Event event)
{
  switch (event) {
    case Event::kSelfTestPasses: machine.self_test_passed(); break;
    case Event::kSelfTestFails: machine.self_test_failed("test"); break;
    case Event::kEnable: enable(machine, RobotMode::SOURCE_TELEOP, RobotMode::TASK_TRAVEL); break;
    case Event::kDisable: disable(machine); break;
    case Event::kLinkLost: machine.link_lost(); break;
    case Event::kFault: machine.fault("test"); break;
  }
}

struct Row
{
  uint8_t from;
  Event event;
  uint8_t to;
};

}  // namespace

TEST(ModeStateMachine, EveryEventInEveryState)
{
  constexpr uint8_t kBoot = RobotMode::STATE_BOOT;
  constexpr uint8_t kDisabled = RobotMode::STATE_DISABLED;
  constexpr uint8_t kEnabled = RobotMode::STATE_ENABLED;
  constexpr uint8_t kFault = RobotMode::STATE_FAULT;
  const std::vector<Row> rows = {
    {kBoot, Event::kSelfTestPasses, kDisabled},
    {kBoot, Event::kSelfTestFails, kFault},
    {kBoot, Event::kEnable, kBoot},
    {kBoot, Event::kDisable, kBoot},
    {kBoot, Event::kLinkLost, kBoot},
    {kBoot, Event::kFault, kBoot},  // the self-test reports faults during BOOT
    {kDisabled, Event::kSelfTestPasses, kDisabled},
    {kDisabled, Event::kSelfTestFails, kDisabled},
    {kDisabled, Event::kEnable, kEnabled},
    {kDisabled, Event::kDisable, kDisabled},
    {kDisabled, Event::kLinkLost, kDisabled},
    {kDisabled, Event::kFault, kFault},
    {kEnabled, Event::kSelfTestPasses, kEnabled},
    {kEnabled, Event::kSelfTestFails, kEnabled},
    {kEnabled, Event::kEnable, kEnabled},
    {kEnabled, Event::kDisable, kDisabled},
    {kEnabled, Event::kLinkLost, kDisabled},
    {kEnabled, Event::kFault, kFault},
    {kFault, Event::kSelfTestPasses, kFault},
    {kFault, Event::kSelfTestFails, kFault},
    {kFault, Event::kEnable, kFault},  // R4: clear first, then enable
    {kFault, Event::kDisable, kDisabled},  // the clear, with the cause gone
    {kFault, Event::kLinkLost, kFault},
    {kFault, Event::kFault, kFault},
  };
  for (const Row & row : rows) {
    auto machine = machine_in(row.from);
    apply(machine, row.event);
    EXPECT_EQ(machine.state(), row.to) <<
      "from state " << static_cast<int>(row.from) << " on " << name(row.event);
  }
}

// Refusals and their reasons.

TEST(ModeStateMachine, EnableRefusedWithoutAHeartbeat)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  Conditions conditions = ready();
  conditions.link_ok = false;
  const Decision decision =
    enable(machine, RobotMode::SOURCE_TELEOP, RobotMode::TASK_TRAVEL, conditions);
  EXPECT_FALSE(decision.accepted);
  EXPECT_EQ(decision.reason, "no operator heartbeat");
  EXPECT_EQ(machine.state(), RobotMode::STATE_DISABLED);
}

TEST(ModeStateMachine, EnableRefusedWithoutASource)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  EXPECT_FALSE(enable(machine, RobotMode::SOURCE_NONE, RobotMode::TASK_TRAVEL).accepted);
  EXPECT_EQ(machine.state(), RobotMode::STATE_DISABLED);
}

TEST(ModeStateMachine, EnableRefusedWithoutATaskMode)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  EXPECT_FALSE(enable(machine, RobotMode::SOURCE_TELEOP, RobotMode::TASK_NONE).accepted);
  EXPECT_EQ(machine.state(), RobotMode::STATE_DISABLED);
}

TEST(ModeStateMachine, OnlyEnabledOrDisabledCanBeRequested)
{
  auto machine = machine_in(RobotMode::STATE_ENABLED);
  const Decision decision = machine.request_mode(
    RobotMode::STATE_FAULT, RobotMode::SOURCE_NONE, RobotMode::TASK_NONE, ready());
  EXPECT_FALSE(decision.accepted);
  EXPECT_EQ(machine.state(), RobotMode::STATE_ENABLED);
}

TEST(ModeStateMachine, ClearRefusedWhileTheCauseIsThere)
{
  auto machine = machine_in(RobotMode::STATE_FAULT);
  Conditions conditions = ready();
  conditions.active_fault = "drive gate: controller 1 missing";
  const Decision decision = disable(machine, conditions);
  EXPECT_FALSE(decision.accepted);
  EXPECT_EQ(decision.reason, "the fault is still there: drive gate: controller 1 missing");
  EXPECT_EQ(machine.state(), RobotMode::STATE_FAULT);
}

TEST(ModeStateMachine, ASecondFaultKeepsTheFirstReason)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  machine.fault("first");
  machine.fault("second");
  EXPECT_EQ(machine.reason(), "first");
}

// Entry guards, for both an enable and a task mode change while enabled.

namespace
{

struct GuardRow
{
  uint8_t task;
  std::optional<bool> excavator_stowed;
  std::optional<bool> hatch_closed;
  bool accepted;
};

}  // namespace

TEST(ModeStateMachine, EntryGuards)
{
  const std::vector<GuardRow> rows = {
    {RobotMode::TASK_TRAVEL, true, true, true},
    {RobotMode::TASK_TRAVEL, false, true, false},
    {RobotMode::TASK_TRAVEL, true, false, false},
    {RobotMode::TASK_TRAVEL, std::nullopt, std::nullopt, false},
    {RobotMode::TASK_EXCAVATE, false, true, true},
    {RobotMode::TASK_EXCAVATE, true, false, false},
    {RobotMode::TASK_EXCAVATE, true, std::nullopt, false},
    {RobotMode::TASK_DUMP, true, false, true},
    {RobotMode::TASK_DUMP, false, true, false},
    {RobotMode::TASK_DUMP, std::nullopt, true, false},
  };
  for (const GuardRow & row : rows) {
    Conditions conditions = ready();
    conditions.excavator_stowed = row.excavator_stowed;
    conditions.hatch_closed = row.hatch_closed;

    auto disabled = machine_in(RobotMode::STATE_DISABLED);
    const Decision on_enable =
      enable(disabled, RobotMode::SOURCE_TELEOP, row.task, conditions);
    EXPECT_EQ(on_enable.accepted, row.accepted) <<
      "enable into task " << static_cast<int>(row.task) << ": " << on_enable.reason;

    // From DUMP, so every row's task is a change (DUMP's own rows start from TRAVEL).
    const uint8_t start =
      row.task == RobotMode::TASK_DUMP ? RobotMode::TASK_TRAVEL : RobotMode::TASK_DUMP;
    auto enabled = machine_in(RobotMode::STATE_DISABLED);
    ASSERT_TRUE(enable(enabled, RobotMode::SOURCE_TELEOP, start).accepted);
    const Decision on_change = enable(enabled, RobotMode::SOURCE_TELEOP, row.task, conditions);
    EXPECT_EQ(on_change.accepted, row.accepted) <<
      "change to task " << static_cast<int>(row.task) << ": " << on_change.reason;
    EXPECT_EQ(enabled.task(), row.accepted ? row.task : start);
  }
}

TEST(ModeStateMachine, NoTelemetrySaysSo)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  Conditions conditions = ready();
  conditions.excavator_stowed.reset();
  const Decision decision =
    enable(machine, RobotMode::SOURCE_TELEOP, RobotMode::TASK_TRAVEL, conditions);
  EXPECT_EQ(
    decision.reason, "no mechanism telemetry, so the excavator is not known to be stowed");
}

TEST(ModeStateMachine, ServiceRefusedUnlessAllowed)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  const Decision decision = enable(machine, RobotMode::SOURCE_TELEOP, RobotMode::TASK_SERVICE);
  EXPECT_FALSE(decision.accepted);
  EXPECT_EQ(decision.reason, "SERVICE is off: the allow_service parameter is false");
}

TEST(ModeStateMachine, ServiceIsTeleopOnly)
{
  Conditions conditions = ready();
  conditions.allow_service = true;

  auto in_auto = machine_in(RobotMode::STATE_DISABLED);
  EXPECT_FALSE(
    enable(in_auto, RobotMode::SOURCE_AUTO, RobotMode::TASK_SERVICE, conditions).accepted);

  auto in_teleop = machine_in(RobotMode::STATE_DISABLED);
  ASSERT_TRUE(
    enable(in_teleop, RobotMode::SOURCE_TELEOP, RobotMode::TASK_SERVICE, conditions).accepted);
  // Switching to AUTO while staying in SERVICE is refused too.
  const Decision to_auto =
    enable(in_teleop, RobotMode::SOURCE_AUTO, RobotMode::TASK_SERVICE, conditions);
  EXPECT_FALSE(to_auto.accepted);
  EXPECT_EQ(to_auto.reason, "SERVICE is TELEOP only");
  EXPECT_EQ(in_teleop.source(), RobotMode::SOURCE_TELEOP);
}

// R8: switching between TELEOP and AUTO while ENABLED keeps the task mode, and the robot
// stays ENABLED.
TEST(ModeStateMachine, SwitchSourceWithoutStopping)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  ASSERT_TRUE(enable(machine, RobotMode::SOURCE_TELEOP, RobotMode::TASK_EXCAVATE).accepted);
  ASSERT_TRUE(enable(machine, RobotMode::SOURCE_AUTO, RobotMode::TASK_EXCAVATE).accepted);
  EXPECT_EQ(machine.state(), RobotMode::STATE_ENABLED);
  EXPECT_EQ(machine.source(), RobotMode::SOURCE_AUTO);
  EXPECT_EQ(machine.task(), RobotMode::TASK_EXCAVATE);
}

// Taking control in EXCAVATE with the excavator lowered warns but is never refused.
TEST(ModeStateMachine, TakingControlWhileDiggingWarns)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  Conditions digging = ready();
  digging.excavator_stowed = false;
  ASSERT_TRUE(
    enable(machine, RobotMode::SOURCE_AUTO, RobotMode::TASK_EXCAVATE, digging).accepted);
  const Decision decision =
    enable(machine, RobotMode::SOURCE_TELEOP, RobotMode::TASK_EXCAVATE, digging);
  EXPECT_TRUE(decision.accepted);
  EXPECT_NE(decision.reason.find("warning: the excavator is not stowed"), std::string::npos) <<
    decision.reason;
  EXPECT_EQ(machine.source(), RobotMode::SOURCE_TELEOP);
}

// The task sequencer's requests.

TEST(ModeStateMachine, TaskRequestAcceptedInAuto)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  ASSERT_TRUE(enable(machine, RobotMode::SOURCE_AUTO, RobotMode::TASK_TRAVEL).accepted);
  const Decision decision = machine.request_task(RobotMode::TASK_EXCAVATE, ready());
  EXPECT_TRUE(decision.accepted) << decision.reason;
  EXPECT_EQ(machine.task(), RobotMode::TASK_EXCAVATE);
  EXPECT_EQ(machine.source(), RobotMode::SOURCE_AUTO);
}

TEST(ModeStateMachine, TaskRequestRefusedUnlessEnabledInAuto)
{
  auto teleop = machine_in(RobotMode::STATE_ENABLED);
  EXPECT_FALSE(teleop.request_task(RobotMode::TASK_EXCAVATE, ready()).accepted);
  EXPECT_EQ(teleop.task(), RobotMode::TASK_TRAVEL);

  // R2: the sequencer can never enable the robot.
  for (uint8_t state : {RobotMode::STATE_BOOT, RobotMode::STATE_DISABLED,
      RobotMode::STATE_FAULT})
  {
    auto machine = machine_in(state);
    EXPECT_FALSE(machine.request_task(RobotMode::TASK_TRAVEL, ready()).accepted);
    EXPECT_EQ(machine.state(), state);
  }
}

TEST(ModeStateMachine, TaskRequestCannotChooseService)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  ASSERT_TRUE(enable(machine, RobotMode::SOURCE_AUTO, RobotMode::TASK_TRAVEL).accepted);
  Conditions conditions = ready();
  conditions.allow_service = true;
  EXPECT_FALSE(machine.request_task(RobotMode::TASK_SERVICE, conditions).accepted);
  EXPECT_EQ(machine.task(), RobotMode::TASK_TRAVEL);
}

TEST(ModeStateMachine, TaskRequestChecksTheEntryGuard)
{
  auto machine = machine_in(RobotMode::STATE_DISABLED);
  ASSERT_TRUE(enable(machine, RobotMode::SOURCE_AUTO, RobotMode::TASK_EXCAVATE).accepted);
  Conditions lowered = ready();
  lowered.excavator_stowed = false;
  const Decision decision = machine.request_task(RobotMode::TASK_DUMP, lowered);
  EXPECT_FALSE(decision.accepted);
  EXPECT_EQ(decision.reason, "excavator not stowed");
  EXPECT_EQ(machine.task(), RobotMode::TASK_EXCAVATE);
}
