# The robot's mode, published by mode_manager on /robot/mode.
# Operating modes design, section 3.

uint8 STATE_BOOT=0
uint8 STATE_DISABLED=1
uint8 STATE_ENABLED=2
uint8 STATE_FAULT=3

uint8 SOURCE_NONE=0
uint8 SOURCE_TELEOP=1
uint8 SOURCE_AUTO=2

uint8 TASK_NONE=0
uint8 TASK_TRAVEL=1
uint8 TASK_EXCAVATE=2
uint8 TASK_DUMP=3
uint8 TASK_SERVICE=4

uint8 state                     # one of STATE_*, no unit
uint8 source                    # one of SOURCE_*, no unit; SOURCE_NONE unless ENABLED
uint8 task                      # one of TASK_*, no unit; TASK_NONE unless ENABLED
string reason                   # why the robot is in this state, such as "link lost"; free text
builtin_interfaces/Time since   # when the robot entered this state, s and ns since the epoch
