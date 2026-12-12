# The mechanism's state, published by mechanism_controller on /mechanism/telemetry.
# Mechanism design, section 3.

std_msgs/Header header      # stamp: when the state was read, s and ns
bool excavator_stowed       # the stowed signal (operating modes open question 4), true or false
bool hatch_closed           # the hatch closed signal (operating modes open question 4), true or false
float64 depth_position      # m, the two depth actuators' mean; NaN if unknown
float64 depth_mismatch      # m, how far apart the two depth actuators are
FunctionTelemetry[] functions  # one per function: depth, excavator, conveyor, hatch
