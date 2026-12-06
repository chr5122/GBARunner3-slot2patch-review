#include "common.h"
#include "Slot2Diag.h"

// Unused Slot-2 SD log flushing removed (x1HeartbeatEnabled was permanently false).
extern "C" [[gnu::section(".ewram")]]
void slot2DiagTrace(u32, u8, u8) {}

extern "C" [[gnu::section(".ewram")]]
void slot2DiagVblankHook(void) {}
