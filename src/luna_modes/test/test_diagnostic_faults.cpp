// Unit tests for DiagnosticFaults: an ERROR stays active until the same status reports
// something else, and statuses are kept apart by name.

#include <gtest/gtest.h>

#include "luna_modes/diagnostic_faults.hpp"

using luna_modes::DiagnosticFaults;

TEST(DiagnosticFaults, NoneAtFirst)
{
  const DiagnosticFaults faults;
  EXPECT_EQ(faults.active(), "");
}

TEST(DiagnosticFaults, AnErrorIsActive)
{
  DiagnosticFaults faults;
  faults.update("drive gate", true, "controller 1 missing");
  EXPECT_EQ(faults.active(), "drive gate: controller 1 missing");
}

TEST(DiagnosticFaults, WarningsAreNotFaults)
{
  DiagnosticFaults faults;
  faults.update("drive gate", false, "stall");
  EXPECT_EQ(faults.active(), "");
}

TEST(DiagnosticFaults, OkFromTheSameStatusClearsIt)
{
  DiagnosticFaults faults;
  faults.update("drive gate", true, "controller 1 missing");
  faults.update("drive gate", false, "ok");
  EXPECT_EQ(faults.active(), "");
}

TEST(DiagnosticFaults, OkFromAnotherStatusDoesNot)
{
  DiagnosticFaults faults;
  faults.update("drive gate", true, "controller 1 missing");
  faults.update("mechanism gate", false, "ok");
  EXPECT_EQ(faults.active(), "drive gate: controller 1 missing");
}
