#include "HackManager.h"
#include "fh_constants.h"
#include "common/klib/Asm6502.h"

#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

// shield front: the game hands out sprite entries by turns to the two halves
// of the sprite table, and swaps the halves every frame. the shield is drawn
// before the body, so it stays in front only of the body tiles that land in
// its own half. which half a body tile lands in depends on how many tiles
// were drawn before it: a hero redrawn with an empty cell in the head row
// moves the torso to the other half, and the shield flickers over it.
//
// here the shield is drawn twice, so that each shield tile has a copy in
// each half, ahead of every body tile. the helper looks at where the first
// copy ended: after an even number of tiles the next entry is in the half the
// shield started in, and one entry is skipped so the second copy starts in
// the other half. after an odd number nothing is skipped. when nothing was
// drawn nothing is spent. so the shield's frames can be any shape as well.
//
// the five places that draw the shield, the body and the weapon are in bank
// 15 and call the shield routine in bank 14 directly, so the helper sits in
// bank 14. they are the same in every region. no ram.
namespace {
	constexpr byte BANK{ 14 };
	// the next sprite entry: bit 5 is the half, the low five bits the entry
	constexpr byte SLOT{ 0x25 }, HALF{ 0x20 };
	constexpr std::array<word, 5> SITES{ 0xdb56, 0xdbb5, 0xdbd3, 0xdc02, 0xdc5c };
	constexpr std::array<byte, 3> SITE_ORIG{ 0x20, 0x82, 0xb9 };
	// the shield routine draws nothing during a dialogue or without a shield
	constexpr std::array<byte, 12> SHIELD_ORIG{ 0xad, 0xc7, 0x03, 0x10, 0x4d, 0xad, 0xbf, 0x03, 0x30, 0x48, 0xc9, 0x03 };
	constexpr std::array<byte, 6> SLOT_ORIG{ 0xa5, 0x25, 0x49, 0x20, 0x85, 0x25 };

	template<std::size_t N>
	void require_site(const std::vector<byte>& p_rom, byte p_bank, word p_addr, const std::array<byte, N>& p_orig) {
		const auto off{ klib::Asm6502::get_file_offset(p_bank, p_addr) };
		for (std::size_t i{ 0 }; i < N; ++i)
			if (off + i >= p_rom.size() || p_rom[off + i] != p_orig[i])
				throw std::runtime_error(std::format("AtlasDevShieldFront: the vanilla site at ${:04x} is not intact", p_addr));
	}
}

word fh::HackManager::install_AtlasDevShieldFront(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack&) {
	const std::string name{ "AtlasDevShieldFront" };

	// ownership checks first, so a refused install leaves the rom byte identical
	for (const word site : SITES)
		require_site(p_rom, 15, site, SITE_ORIG);
	require_site(p_rom, BANK, fh::ROM::Player_DrawShield, SHIELD_ORIG);
	require_site(p_rom, 15, fh::ROM::Sprites_IncNextSpriteSlot, SLOT_ORIG);

	klib::Asm6502 code;
	code.lda_zp(SLOT);
	code.pha();
	code.jsr(fh::ROM::Player_DrawShield);
	code.pla();
	code.eor_zp(SLOT);
	code.beq("@again");        // nothing was drawn
	code.and_imm(HALF);
	code.bne("@again");        // odd number of tiles, the half already changed
	code.jsr(fh::ROM::Sprites_IncNextSpriteSlot);
	code.label("@again");
	code.jmp(fh::ROM::Player_DrawShield);
	const std::size_t size{ code.size() };
	const auto off{ klib::Asm6502::get_file_offset(BANK, cpu_addr) };
	for (std::size_t i{ 0 }; i < size; ++i)
		if (off + i >= p_rom.size() || p_rom[off + i] != 0xff)
			throw std::runtime_error(std::format("{}: bank 14 space at ${:04x} is not free", name, cpu_addr + i));
	code.apply_hack_and_clear(p_rom, BANK, cpu_addr);

	for (const word site : SITES) {
		code.jsr(cpu_addr);
		code.apply_hack_and_clear(p_rom, 15, site);
	}
	return static_cast<word>(cpu_addr + size);
}
