#include "HackManager.h"
#include "fh_constants.h"
#include "fe/fe_constants.h"
#include "fe/ROM_Manager.h"
#include "fe/nes_constants.h"
#include "common/klib/Asm6502.h"
#include <stdexcept>

void fh::HackManager::install_hack_surom_expansion(const fe::Config& p_config, std::vector<byte>& p_rom) {
	if (p_rom.size() != fe::nc::VANILLA_ROM_SIZE || p_rom[4] != fe::nc::VANILLA_BANK_COUNT)
		throw std::runtime_error("ROM not eligible for expansion");

	const auto bank15_free{ fe::ROM_Manager::parse_bank_15_free_ranges(p_config) };
	if (bank15_free.empty())
		throw std::runtime_error("No free space configured in bank15");
	const auto cpu_range{ fe::ROM_Manager::file_range_to_cpu_range(bank15_free.back()) };
	const word cpu_addr{ static_cast<word>(cpu_range.first) };

	klib::Asm6502 code;
	code.txa();
	code.and_imm(0x10);
	code.sta_abs(0xbfff);
	code.lsr_a();
	code.sta_abs(0xbfff);
	code.lsr_a();
	code.sta_abs(0xbfff);
	code.lsr_a();
	code.sta_abs(0xbfff);
	code.lsr_a();
	code.sta_abs(0xbfff);
	code.txa();
	code.and_imm(0x0f);
	code.sta_abs(0xffff);
	code.lsr_a();
	code.sta_abs(0xffff);
	code.lsr_a();
	code.sta_abs(0xffff);
	code.lsr_a();
	code.sta_abs(0xffff);
	code.lsr_a();
	code.sta_abs(0xffff);
	code.rts();
	const word next_addr{ code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr) };
	if (static_cast<std::size_t>(next_addr) > cpu_range.second)
		throw std::runtime_error("Not enough free space in bank 15 to install the bank switch routine");

	// call site 1
	code.jsr(cpu_addr);
	code.nop(17);
	code.apply_hack_and_clear(p_rom, 15, ROM::MMC1_UpdateROMBank_SerialWrite);
	// call site 2
	code.jmp(cpu_addr);
	code.apply_hack_and_clear(p_rom, 15, ROM::MMC1_EnsurePRG_fastPath);

	p_rom.resize(p_rom.size() + fe::nc::VANILLA_BANK_COUNT * fe::nc::PRG_BANK_SIZE, 0xff);
	fe::ROM_Manager::duplicate_static_bank(p_rom);

	// update iNES header
	p_rom.at(4) = fe::nc::EXPANDED_BANK_COUNT;
}

void fh::HackManager::install_hack_mmc3_and_expand(const fe::Config& p_config, std::vector<byte>& p_rom) {
	constexpr byte ZP_MMC3_SelectedRegister{ RAM::ZP_MMC1_ShiftSync };

	if (p_rom.size() != fe::nc::VANILLA_ROM_SIZE ||
		p_rom.at(4) != fe::nc::VANILLA_BANK_COUNT ||
		fe::ROM_Manager::is_mmc3(p_rom))
		throw std::runtime_error("ROM not eligible for MMC3 conversion");

	const auto bank15_free{ fe::ROM_Manager::parse_bank_15_free_ranges(p_config) };
	if (bank15_free.empty())
		throw std::runtime_error("No free space configured in bank15");

	const auto cpu_range{ fe::ROM_Manager::file_range_to_cpu_range(bank15_free.back()) };
	const word MMC3_ResetEntry{ static_cast<word>(cpu_range.first) };

	if (cpu_range.first < 0xe000 ||
		cpu_range.first + 9 > cpu_range.second ||
		cpu_range.first + 9 > ROM::InterruptVectorTable)
		throw std::runtime_error("Not enough free space in the upper 8 KiB of bank 15 for MMC3 reset routine");

	const word MMC3_IRQPPUCtrl{ get_SRAM_savefile_end_addr() };
	const word MMC3_IRQScrollX{ static_cast<word>(MMC3_IRQPPUCtrl + 1) };
	const word MMC3_PRGBankLo{ static_cast<word>(MMC3_IRQScrollX + 1) };
	const word MMC3_PRGBankHi{ static_cast<word>(MMC3_PRGBankLo + 1) };

	klib::Asm6502 code;

	code.jsr(ROM::MMC3_UpdateAudio);
	code.jsr(ROM::MMC3_RestoreMapperState);
	code.jmp(ROM::OnInterrupt_PopAndReturn);
	code.apply_hack_and_clear(p_rom, 15, ROM::OnInterrupt_UpdateAudio_LDA_Bank);

	// replace the second NMI audio update path
	code.jsr(ROM::MMC3_UpdateAudio);
	code.jsr(ROM::MMC3_RestoreMapperState);
	code.jmp(ROM::OnInterrupt_UpdateInput);
	code.apply_hack_and_clear(p_rom, 15, ROM::OnInterrupt_UpdateAudioAndInput);

	// replace sprite zero polling and delay with scanline IRQ setup
	code.lda_abs(PPU::PPU_STATUS);
	code.lda_zp(RAM::ZP_CameraNametableParity);
	code.and_imm(0x01);
	code.ora_zp(RAM::ZP_PPU_ControlFlags);
	code.sta_abs(MMC3_IRQPPUCtrl);
	code.jmp(ROM::MMC3_SetupHUDIRQ);
	code.apply_hack_and_clear(p_rom, 15, ROM::PPU_WaitForSprite0);

	// initialize MMC3 and select the initial bank

	// disable APU frame IRQs and clear pending frame IRQ
	code.lda_imm(0x40);
	code.sta_abs(APU::APU_FRAME_COUNTER);
	code.lda_abs(APU::APU_STATUS);
	code.sta_abs(MMC3::MMC3_IRQDisable); // disable and acknowledge any pending MMC3 IRQ
	code.cli();

	// initialize all six CHR banking registers
	code.ldx_imm(0x05);
	code.label("@chr_loop");
	code.stx_abs(MMC3::MMC3_BankSelect);
	code.lda_abs_x("@chr_banks");
	code.sta_abs(MMC3::MMC3_BankData);
	code.dex();
	code.bpl("@chr_loop");

	// vertical mirroring
	code.lda_imm(0x00);
	code.sta_abs(MMC3::MMC3_Mirroring);

	// enable writable PRG RAM
	code.lda_imm(0x80);
	code.sta_abs(MMC3::MMC3_PRGRAMProtect);

	// initialize the saved and current PRG bank to 14
	code.ldx_imm(14);
	code.stx_abs(RAM::ZP_SavedPRGBank);
	code.jmp(ROM::MMC3_UpdateROMBank);

	// contiguous 8 KiB CHR RAM mapping
	code.label("@chr_banks");
	for (const byte bank : { 0x00, 0x02, 0x04, 0x05, 0x06, 0x07 })
		code.db(bank);

	code.apply_hack_and_clear(p_rom, 15, ROM::Game_InitMMCAndBank);

	// MMC3_UpdateROMBank
	// X = logical 16 KiB PRG bank
	code.stx_abs(RAM::CurrentROMBank);
	code.txa();

	// map the lower 8 KiB bank
	code.ldx_imm(0x06);
	code.stx_zp(ZP_MMC3_SelectedRegister);
	code.stx_abs(MMC3::MMC3_BankSelect);
	code.asl_a();
	code.sta_abs(MMC3_PRGBankLo);
	code.sta_abs(MMC3::MMC3_BankData);

	// map the upper 8 KiB bank
	code.inx();
	code.stx_zp(ZP_MMC3_SelectedRegister);
	code.stx_abs(MMC3::MMC3_BankSelect);
	code.ora_imm(0x01);
	code.sta_abs(MMC3_PRGBankHi);
	code.sta_abs(MMC3::MMC3_BankData);

	// restore X to the logical bank number
	code.ldx_abs(RAM::CurrentROMBank);
	code.lda_imm(0x00);
	code.rts();

	code.apply_hack_and_clear(p_rom, 15, ROM::MMC3_UpdateROMBank);

	// mmc3 scanline IRQ handler
	code.sta_abs(MMC3::MMC3_IRQDisable);

	// preserve CPU registers
	code.pha();
	code.txa();
	code.pha();
	code.tya();
	code.pha();

	// timing delay
	code.ldx_imm(0x08);
	code.label("@delay");
	code.dex();
	code.bne("@delay");
	code.nop();

	// apply gameplay PPU control and scroll
	code.lda_abs(MMC3_IRQPPUCtrl);
	code.ldx_abs(MMC3_IRQScrollX);
	code.ldy_imm(0x00);

	code.sta_abs(PPU::PPU_CTRL);
	code.stx_abs(PPU::PPU_SCROLL);
	code.sty_abs(PPU::PPU_SCROLL);

	// restore CPU registers
	code.pla();
	code.tay();
	code.pla();
	code.tax();
	code.pla();
	code.rti();

	code.apply_hack_and_clear(p_rom, 15, ROM::MMC3_IRQHandler);

	// temporarily map a logical 16 KiB PRG bank
	// X = logical bank number
	code.txa();
	code.asl_a();
	code.tax();
	code.jsr(ROM::MMC3_SetR6);
	code.inx();
	code.jmp(ROM::MMC3_SetR7);

	code.apply_hack_and_clear(p_rom, 15, ROM::MMC3_TemporaryBankSwitch);

	// map an 8 KiB bank at $8000
	code.lda_imm(0x06);
	code.sta_abs(MMC3::MMC3_BankSelect);
	code.stx_abs(MMC3::MMC3_BankData);
	code.rts();

	code.apply_hack_and_clear(p_rom, 15, ROM::MMC3_SetR6);

	// map an 8 KiB bank at $a000
	code.lda_imm(0x07);
	code.sta_abs(MMC3::MMC3_BankSelect);
	code.stx_abs(MMC3::MMC3_BankData);
	code.rts();

	code.apply_hack_and_clear(p_rom, 15, ROM::MMC3_SetR7);

	// Restore PRG mapping from the shadow variables
	code.ldx_imm(0x06);
	code.stx_abs(MMC3::MMC3_BankSelect);
	code.lda_abs(MMC3_PRGBankLo);
	code.sta_abs(MMC3::MMC3_BankData);

	code.inx();
	code.stx_abs(MMC3::MMC3_BankSelect);
	code.lda_abs(MMC3_PRGBankHi);
	code.sta_abs(MMC3::MMC3_BankData);

	// Restore the previously selected MMC3 register
	code.lda_zp(ZP_MMC3_SelectedRegister);
	code.sta_abs(MMC3::MMC3_BankSelect);
	code.rts();

	code.apply_hack_and_clear(p_rom, 15, ROM::MMC3_RestoreMapperState);

	// temporarily map PRG5 and update audio
	code.ldx_imm(0x05);
	code.jsr(ROM::MMC3_TemporaryBankSwitch);
	code.jsr(ROM::thunk_Music_HandleOnInterrupt);
	code.jsr(ROM::thunk_SoundEffects_HandleOnInterrupt);
	code.rts();

	code.apply_hack_and_clear(p_rom, 15, ROM::MMC3_UpdateAudio);

	// cancel any previously armed MMC3 IRQ before processing NMI
	code.sta_abs(MMC3::MMC3_IRQDisable);
	code.jmp(ROM::OnInterrupt); // Vanilla OnInterrupt

	code.apply_hack_and_clear(p_rom, 15, ROM::MMC3_NMIEntry);

	// preserve horizontal scroll for the upcoming IRQ
	code.lda_zp(RAM::ZP_PPU_ScrollX);
	code.sta_abs(MMC3_IRQScrollX);

	// schedule scanline IRQ
	code.lda_imm(0x20);
	code.sta_abs(MMC3::MMC3_IRQLatch);
	code.sta_abs(MMC3::MMC3_IRQReload);
	code.sta_abs(MMC3::MMC3_IRQEnable);
	code.cli();
	code.rts();

	code.apply_hack_and_clear(p_rom, 15, ROM::MMC3_SetupHUDIRQ);

	// initialize MMC3 banking modes before running vanilla reset code
	code.sei();
	code.lda_imm(0x00);
	code.sta_abs(MMC3::MMC3_BankSelect);
	code.jmp(ROM::Game_Init);
	code.apply_hack_and_clear(p_rom, 15, MMC3_ResetEntry);

	// replace interrupt vectors
	code.dw(ROM::MMC3_NMIEntry);
	code.dw(MMC3_ResetEntry);
	code.dw(ROM::MMC3_IRQHandler);
	code.apply_hack_and_clear(p_rom, 15, ROM::InterruptVectorTable);

	// expand the ROM
	p_rom.resize(p_rom.size() + fe::nc::VANILLA_BANK_COUNT * fe::nc::PRG_BANK_SIZE, 0xff);
	fe::ROM_Manager::duplicate_static_bank(p_rom);

	// update header values

	// PRG ROM: 512 KiB, CHR ROM: none
	p_rom.at(4) = fe::nc::EXPANDED_BANK_COUNT;
	p_rom.at(5) = 0x00;

	// Mapper 4 (MMC3), no battery
	p_rom.at(6) = 0x40;
	p_rom.at(7) &= 0x0f;

	if (fe::ROM_Manager::is_nes_2(p_rom)) {
		p_rom.at(8) = 0x00;  // extended mapper number and submapper
		p_rom.at(9) = 0x00;  // upper PRG/CHR ROM size nibbles
		p_rom.at(10) = 0x07; // 8 KiB volatile PRG RAM
		p_rom.at(11) = 0x07; // 8 KiB volatile CHR RAM
	}
	else {
		p_rom.at(8) = 0x01;  // 8 KiB PRG RAM
	}
}
