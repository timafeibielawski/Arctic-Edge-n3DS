// Safety net for the game's memory accesses. The generated code reaches guest
// RAM directly wherever a recording never saw an access go anywhere else. One
// that does (video memory, scratchpad, the uncached mirror, a wild pointer)
// hits an address the console has not mapped; the handler below carries it out
// through the runtime and the program goes on behind it.
#pragma once
#include <3ds.h>

#include <string>

namespace psprecomp { class Runtime; }

namespace motorstorm::fault {

struct Record {
    u32 pc, address, instruction, guest_pc, guest_ra;
};

// For the calling thread. False when the console refuses.
void install(psprecomp::Runtime &rt);
// Tries loads and stores of every kind on an address that is not mapped.
// Returns "" when all is right, else what was wrong.
std::string self_test();

extern volatile u32 count;   // accesses carried out
extern volatile u32 unknown; // instructions it could not carry out: the program stops
constexpr u32 kRecords = 32;
extern Record records[kRecords]; // the first ones, one per place

} // namespace motorstorm::fault
