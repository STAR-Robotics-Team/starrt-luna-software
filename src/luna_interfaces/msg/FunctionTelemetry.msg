# One mechanism function's state, inside MechanismTelemetry. Mechanism design, section 3.

string name      # depth, excavator, conveyor, or hatch
float64 output   # fraction of full output sent, -1 to 1
float64 current  # A, from its motor controller or its PDP channel; NaN if unknown
bool stalled     # true if stall detection stopped it
bool fault       # true if its motor controller reports a fault or is missing
string reason    # why it is stopped, such as "command timed out"; free text
