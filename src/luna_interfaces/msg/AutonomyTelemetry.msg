# The task sequencer's progress, published on /autonomy/telemetry. Autonomy design, section 3.

uint8 STEP_IDLE=0
uint8 STEP_LOCALIZE=1
uint8 STEP_EXCAVATE=2
uint8 STEP_TRAVEL_LOADED=3
uint8 STEP_DUMP=4
uint8 STEP_TRAVEL_EMPTY=5
uint8 STEP_STOPPED=6

uint8 step                       # one of STEP_*, no unit
uint16 cycles_completed          # count of full dig, travel, dump, travel cycles this run
string reason                    # why the sequencer stopped, such as "no path"; free text
builtin_interfaces/Time since    # when this step started, s and ns since the epoch
