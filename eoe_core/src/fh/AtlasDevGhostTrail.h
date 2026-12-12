#ifndef FH_ATLAS_DEV_GHOST_TRAIL_H
#define FH_ATLAS_DEV_GHOST_TRAIL_H

#include <cstddef>
#include <cstdint>
#include <vector>

using byte = unsigned char;
using word = uint16_t;

// what AtlasDevTownsfolkPanic needs from AtlasDevGhostTrail. the trail sits
// on all three scheduler PRE vectors, and its entry is preceded by a
// four byte hook: jmp <done> / done: rts. every frame the trail runs it
// ends by jumping to the hook, so a modifier repoints the jmp operand at
// its own code, which ends with rts.
namespace fh::agt {

	constexpr byte KIND{ 0x01 };
	constexpr std::size_t HOOK_SIZE{ 4 };

	// the cpu address of the hook's jmp operand, or 0 when the trail is not
	// installed, its hook is not intact, or a modifier already holds it
	word find_free_hook(const std::vector<byte>& p_rom);
}

#endif
