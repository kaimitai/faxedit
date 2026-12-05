#ifndef FH_ATLAS_DEV_FRAME_SCHEDULER_H
#define FH_ATLAS_DEV_FRAME_SCHEDULER_H

#include <cstdint>
#include <optional>
#include <vector>

using byte = unsigned char;
using word = uint16_t;

// public abi of the AtlasDevFrameScheduler general hack, for role hacks
// that build on it. the core is cursor allocated in bank 15; discover its
// base from the tick hook at $c9af (jsr <base> / nop / nop), then patch
// the offsets below relative to that base.
namespace fh::afs {

	// ram (fixed): three slots, 16 bit frame counter, busy latch, init marker
	constexpr word RAM_SLOT0{ 0x04d8 };
	constexpr word RAM_SLOT1{ 0x04d9 };
	constexpr word RAM_SLOT2{ 0x04da };
	constexpr word RAM_CNT_LO{ 0x04db };
	constexpr word RAM_CNT_HI{ 0x04dc };
	constexpr word RAM_HEAVY{ 0x04dd };
	constexpr word RAM_INIT{ 0x04de };

	// block size and offsets relative to the discovered base. a slot's PRE
	// vector operand must hold a fixed bank ($c000 and up) handler address;
	// the handler is called with the slot's kind byte in A, before OAM DMA,
	// on frames where the engine's ppu queue and nametable strips are idle.
	// the POST vector runs with bank 9 switched in, after the frame's last
	// deadline critical ppu write. the POST lane is unclaimed only while
	// its operand points to base plus OFF_STUB and OFF_POSTARMED is zero;
	// a role installer must verify both before claiming it. a boot slot is
	// free to an installer only when its arm byte is zero and its PRE
	// operand still points to base plus OFF_STUB. reusing an existing kind
	// likewise requires the role's expected PRE operand. this is build-time
	// ownership only: the current runtime role opcodes retain no persistent
	// kind-to-slot affinity and are composition-safe only while candidate
	// zero RAM slots have stub PRE vectors. persistent affinity for boot-off
	// non-stub PRE roles requires a future ABI extension.
	//
	// kinds $80 to $ff are gate only: a slot holding one is armed, cleared
	// and tested exactly like any other kind, but the tick never calls its
	// PRE vector, so a hack that only needs a runtime switch costs the tick
	// nothing beyond the slot test. kinds $01 to $7f are called as before.
	constexpr byte GATE_ONLY_KIND{ 0x80 };
	constexpr std::size_t CORE_SIZE{ 156 };
	constexpr std::size_t OFF_TRAMP{ 0x73 };       // trampoline entry (hook 2 target)
	constexpr std::size_t OFF_PRE0{ 0x57 };        // jsr operand, slot 0
	constexpr std::size_t OFF_PRE1{ 0x61 };        // jsr operand, slot 1
	constexpr std::size_t OFF_PRE2{ 0x6b };        // jsr operand, slot 2
	constexpr std::size_t OFF_POST{ 0x8d };        // jsr operand, POST lane
	constexpr std::size_t OFF_STUB{ 0x97 };        // default RTS target
	constexpr std::size_t OFF_POSTARMED{ 0x98 };   // 0 = POST disabled
	constexpr std::size_t OFF_ARM0{ 0x99 };        // three arm table bytes

	// returns the core's base cpu address, or 0 if the scheduler is not
	// installed. fails closed: both hooks must carry jsr/nop/nop with the
	// second targeting base plus OFF_TRAMP, the block must fit the fixed
	// bank, and every immutable core byte must match the reference
	// emission; only the documented patch sites (vectors, postarmed, arm
	// table) may differ. safe on truncated or arbitrary input.
	word find_base(const std::vector<byte>& p_rom);

	// an unused POST lane has marker 0 and points to the core stub.
	// a claimed lane has marker 1 and points to occupied bank 9 space,
	// which is mapped while POST runs. this checks the lane state;
	// the role still has to know it can chain to the previous handler.
	struct PostChain {
		bool chained;
		word target;
	};
	PostChain validate_post_chain_state(const std::vector<byte>& p_rom,
		std::size_t p_scheduler, word p_base, const char* p_role_name);

	// reuse the kind's slot, or take the first slot with arm 0 and PRE
	// pointing to the stub. armed=0 takes no slot and refuses an already
	// armed copy of the kind, so a dormant install really stays dormant.
	std::optional<std::size_t> select_post_arm_site(
		const std::vector<byte>& p_rom, std::size_t p_scheduler, word p_base,
		byte p_kind, bool p_arm_at_boot, const char* p_role_name);

	// first bank 9 span filled with $ff, including an exact fit at the
	// end of the bank, or at $a000 on a 16 bank rom. zero means there
	// is no room.
	word find_pristine_post_bank9_org(const std::vector<byte>& p_rom, std::size_t p_size);
}

#endif
