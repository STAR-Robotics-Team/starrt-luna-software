# One command for one mechanism function, on /mechanism/<function>/command and its
# /teleop/ and /auto/ sources. Mechanism design, section 3.

uint8 MODE_OUTPUT=0     # value is a fraction of full output, -1 to 1
uint8 MODE_POSITION=1   # value is a target position, in the joint's units (depth: m)

std_msgs/Header header  # stamp: when the input that caused the command was read, s and ns
uint8 mode              # one of MODE_*, no unit
float64 value           # MODE_OUTPUT: fraction, -1 to 1; MODE_POSITION: m for depth
