#include "Asm6502.h"
#include <algorithm>
#include <cassert>
#include <format>
#include <stdexcept>

constexpr std::size_t INES_HEADER_SIZE{ 0x10 };
constexpr std::size_t PRG_BANK_SIZE{ 0x4000 };

const std::vector<byte>& klib::Asm6502::bytes(void) const {
	return m_bytes;
}

std::size_t klib::Asm6502::size(void) const {
	return m_bytes.size();
}

std::size_t klib::Asm6502::get_file_offset(byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr) {
	if (p_cpu_addr < p_cpu_min_addr)
		throw std::runtime_error(std::format(
			"CPU address ${:04X} is below minimum CPU address ${:04X}",
			p_cpu_addr, p_cpu_min_addr));

	return INES_HEADER_SIZE +
		PRG_BANK_SIZE * static_cast<std::size_t>(p_bank_no) +
		static_cast<std::size_t>(p_cpu_addr - p_cpu_min_addr);
}

std::size_t klib::Asm6502::get_file_offset(byte p_bank_no, word p_cpu_addr) {
	return get_file_offset(p_bank_no, p_cpu_addr, get_cpu_min_addr(p_bank_no));
}

klib::RomAddress klib::Asm6502::get_rom_address(std::size_t p_file_offset) {
	const std::size_t prg_offset{ p_file_offset - INES_HEADER_SIZE };

	const byte bank{ static_cast<byte>(prg_offset / PRG_BANK_SIZE) };
	const word cpu_min_addr{ get_cpu_min_addr(bank) };

	const word cpu_addr{ static_cast<word>(cpu_min_addr + prg_offset % PRG_BANK_SIZE) };

	return RomAddress{
		.Bank = bank,
		.CpuAddr = cpu_addr
	};
}

word klib::Asm6502::get_cpu_min_addr(byte p_bank_no) {
	return p_bank_no == 15 || p_bank_no == 31 ? 0xc000 : 0x8000;
}

void klib::Asm6502::label(const std::string& p_name) {
	if (m_labels.contains(p_name))
		throw std::runtime_error(std::format("Duplicate label: {}", p_name));

	m_labels[p_name] = m_bytes.size();
}

void klib::Asm6502::clear(void) {
	m_bytes.clear();
	m_labels.clear();
	m_branch_refs.clear();
	m_jump_refs.clear();
}

void klib::Asm6502::emit(byte p_byte) {
	m_bytes.push_back(p_byte);
}

void klib::Asm6502::emit(sbyte p_byte) {
	emit(static_cast<byte>(p_byte));
}

void klib::Asm6502::emit_word(word p_word) {
	emit(static_cast<byte>(p_word & 0xff));
	emit(static_cast<byte>((p_word >> 8) & 0xff));
}

void klib::Asm6502::resolve_labels(word p_base_cpu_addr) {
	for (const auto& branch : m_branch_refs) {

		auto it{ m_labels.find(branch.label) };
		if (it == m_labels.end())
			throw std::runtime_error(std::format("Undefined label: {}", branch.label));

		const auto target = static_cast<std::ptrdiff_t>(it->second);
		const auto next = static_cast<std::ptrdiff_t>(branch.offset + 1);
		const auto delta = target - next;

		if (delta < -128 || delta > 127)
			throw std::runtime_error(std::format("Branch out of range: {}", branch.label));

		m_bytes[branch.offset] = static_cast<byte>(static_cast<sbyte>(delta));
	}

	// Label-targeted JMPs carry a full 16-bit operand, so unlike branches they
	// have no range limit; the absolute address is the hack's base plus the
	// label's offset, which apply_hack supplies when the code is placed.

	// we also support #<label for lo bytes and and #>label for hi bytes
	for (const auto& jump : m_jump_refs) {

		auto it{ m_labels.find(jump.label) };
		if (it == m_labels.end())
			throw std::runtime_error(std::format("Undefined label: {}", jump.label));

		const auto target = static_cast<word>(static_cast<int>(p_base_cpu_addr) +
			static_cast<int>(it->second) + jump.address_offset);

		switch (jump.type) {
		case LabelRefType::Absolute:
			m_bytes[jump.offset] = static_cast<byte>(target & 0xff);
			m_bytes[jump.offset + 1] = static_cast<byte>((target >> 8) & 0xff);
			break;

		case LabelRefType::LoByte:
			m_bytes[jump.offset] = static_cast<byte>(target & 0xff);
			break;

		case LabelRefType::HiByte:
			m_bytes[jump.offset] = static_cast<byte>(target >> 8);
			break;
		}
	}
}

void klib::Asm6502::branch(byte p_opcode, const std::string& p_label) {
	emit(p_opcode);

	m_branch_refs.push_back({
		m_bytes.size(),
		p_label
		});

	emit(byte{ 0 }); // patched later
}

namespace {
	// opcode constants
	constexpr byte OP_PHP{ 0x08 };
	constexpr byte OP_ORA_IMM{ 0x09 };
	constexpr byte OP_ASL_A{ 0x0a };
	constexpr byte OP_ASL_ABS{ 0x0e };
	constexpr byte OP_BPL{ 0x10 };
	constexpr byte OP_CLC{ 0x18 };
	constexpr byte OP_ORA_ABS_Y{ 0x19 };
	constexpr byte OP_JSR{ 0x20 };
	constexpr byte OP_BIT_ZP{ 0x24 };
	constexpr byte OP_ROL_ZP{ 0x26 };
	constexpr byte OP_PLP{ 0x28 };
	constexpr byte OP_ROL_A{ 0x2a };
	constexpr byte OP_BIT_ABS{ 0x2c };
	constexpr byte OP_ORA_ABS{ 0x0d };
	constexpr byte OP_ORA_ZP{ 0x05 };
	constexpr byte OP_EOR_ZP{ 0x45 };
	constexpr byte OP_INC_ABS{ 0xee };
	constexpr byte OP_DEC_ABS{ 0xce };
	constexpr byte OP_AND_ZP{ 0x25 };
	constexpr byte OP_AND_IMM{ 0x29 };
	constexpr byte OP_BMI{ 0x30 };
	constexpr byte OP_SEC{ 0x38 };
	constexpr byte OP_AND_ABS_Y{ 0x39 };
	constexpr byte OP_RTI{ 0x40 };
	constexpr byte OP_LSR_ZP{ 0x46 };
	constexpr byte OP_PHA{ 0x48 };
	constexpr byte OP_EOR_IMM{ 0x49 };
	constexpr byte OP_LSR_A{ 0x4a };
	constexpr byte OP_JMP{ 0x4c };
	constexpr byte OP_BVC{ 0x50 };
	constexpr byte OP_CLI{ 0x58 };
	constexpr byte OP_RTS{ 0x60 };
	constexpr byte OP_ADC_ZP{ 0x65 };
	constexpr byte OP_PLA{ 0x68 };
	constexpr byte OP_ADC_IMM{ 0x69 };
	constexpr byte OP_JMP_IND{ 0x6c };
	constexpr byte OP_ADC_ABS{ 0x6d };
	constexpr byte OP_ROR_ABS{ 0x6e };
	constexpr byte OP_BVS{ 0x70 };
	constexpr byte OP_ADC_IND_Y{ 0x71 };
	constexpr byte OP_SEI{ 0x78 };
	constexpr byte OP_ADC_ABS_Y{ 0x79 };
	constexpr byte OP_ADC_ABS_X{ 0x7d };
	constexpr byte OP_STY_ZP{ 0x84 };
	constexpr byte OP_STA_ZP{ 0x85 };
	constexpr byte OP_STX_ZP{ 0x86 };
	constexpr byte OP_DEY{ 0x88 };
	constexpr byte OP_STY_ABS{ 0x8c };
	constexpr byte OP_STA_ABS{ 0x8d };
	constexpr byte OP_STX_ABS{ 0x8e };
	constexpr byte OP_TXA{ 0x8a };
	constexpr byte OP_BCC{ 0x90 };
	constexpr byte OP_STA_IND_Y{ 0x91 };
	constexpr byte OP_TYA{ 0x98 };
	constexpr byte OP_STA_ABS_X{ 0x9d };
	constexpr byte OP_LDY_IMM{ 0xa0 };
	constexpr byte OP_LDX_IMM{ 0xa2 };
	constexpr byte OP_LDY_ZP{ 0xa4 };
	constexpr byte OP_LDA_ZP{ 0xa5 };
	constexpr byte OP_LDX_ZP{ 0xa6 };
	constexpr byte OP_TAY{ 0xa8 };
	constexpr byte OP_LDA_IMM{ 0xa9 };
	constexpr byte OP_TAX{ 0xaa };
	constexpr byte OP_LDY_ABS{ 0xac };
	constexpr byte OP_LDA_ABS{ 0xad };
	constexpr byte OP_LDX_ABS{ 0xae };
	constexpr byte OP_BCS{ 0xb0 };
	constexpr byte OP_LDA_IND_Y{ 0xb1 };
	constexpr byte OP_LDA_ABS_Y{ 0xb9 };
	constexpr byte OP_TSX{ 0xba };
	constexpr byte OP_LDA_ABS_X{ 0xbd };
	constexpr byte OP_LDX_ABS_Y{ 0xbe };
	constexpr byte OP_CPY_IMM{ 0xc0 };
	constexpr byte OP_CMP_ZP{ 0xc5 };
	constexpr byte OP_DEC_ZP{ 0xc6 };
	constexpr byte OP_DEX{ 0xca };
	constexpr byte OP_CPY_ABS{ 0xcc };
	constexpr byte OP_CMP_ABS{ 0xcd };
	constexpr byte OP_INY{ 0xc8 };
	constexpr byte OP_CMP_IMM{ 0xc9 };
	constexpr byte OP_BNE{ 0xd0 };
	constexpr byte OP_CMP_ABS_Y{ 0xd9 };
	constexpr byte OP_CMP_ABS_X{ 0xdd };
	constexpr byte OP_DEC_ABS_X{ 0xde };
	constexpr byte OP_CPX_IMM{ 0xe0 };
	constexpr byte OP_INC_ZP{ 0xe6 };
	constexpr byte OP_INX{ 0xe8 };
	constexpr byte OP_SBC_IMM{ 0xe9 };
	constexpr byte OP_SBC_ZP{ 0xe5 };
	constexpr byte OP_CPX_ABS{ 0xec };
	constexpr byte OP_SBC_ABS{ 0xed };
	constexpr byte OP_NOP{ 0xea };
	constexpr byte OP_BEQ{ 0xf0 };
	constexpr byte OP_SBC_ABS_Y{ 0xf9 };
	constexpr byte OP_SBC_ABS_X{ 0xfd };
	constexpr byte OP_INC_ABS_X{ 0xfe };
	constexpr byte OP_STA_ABS_Y{ 0x99 };
	constexpr byte OP_LDY_ABS_X{ 0xbc };
	constexpr byte OP_EOR_ABS_X{ 0x5d };
	constexpr byte OP_AND_ABS_X{ 0x3d };
	constexpr byte OP_ORA_ABS_X{ 0x1d };
}

// jumps and calls
void klib::Asm6502::jmp(word p_addr) {
	emit(OP_JMP);
	emit_word(p_addr);
}

void klib::Asm6502::jsr(const std::string& p_label) {
	emit(OP_JSR);

	m_jump_refs.push_back({
		m_bytes.size(),
		p_label
		});

	emit_word(word{ 0 }); // patched later
}

void klib::Asm6502::lda_abs(const std::string& p_label) {
	emit(OP_LDA_ABS);

	m_jump_refs.push_back({
		m_bytes.size(),
		p_label
		});

	emit_word(word{ 0 }); // patched later
}

void klib::Asm6502::ora_abs(word p_addr) {
	emit(OP_ORA_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::ora_abs(const std::string& p_label) {
	emit(OP_ORA_ABS);

	m_jump_refs.push_back({
		m_bytes.size(),
		p_label
		});

	emit_word(word{ 0 }); // patched later
}

void klib::Asm6502::ora_zp(byte p_addr) {
	emit(OP_ORA_ZP);
	emit(p_addr);
}

void klib::Asm6502::eor_zp(byte p_addr) {
	emit(OP_EOR_ZP);
	emit(p_addr);
}

void klib::Asm6502::inc_abs(word p_addr) {
	emit(OP_INC_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::dec_abs(word p_addr) {
	emit(OP_DEC_ABS);
	emit_word(p_addr);
}

std::size_t klib::Asm6502::label_position(const std::string& p_name) const {
	auto it{ m_labels.find(p_name) };
	if (it == m_labels.end())
		throw std::runtime_error(std::format("Undefined label: {}", p_name));
	return it->second;
}

word klib::Asm6502::label_addr(const std::string& p_name, word p_base_cpu_addr) const {
	return static_cast<word>(p_base_cpu_addr + label_position(p_name));
}

void klib::Asm6502::jmp(const std::string& p_label) {
	emit(OP_JMP);

	m_jump_refs.push_back({
		m_bytes.size(),
		p_label
		});

	emit_word(word{ 0 }); // patched later
}

void klib::Asm6502::jmp_ind(word p_addr) {
	emit(OP_JMP_IND);
	emit_word(p_addr);
}

void klib::Asm6502::jsr(word p_addr) {
	emit(OP_JSR);
	emit_word(p_addr);
}

void klib::Asm6502::rts(void) {
	emit(OP_RTS);
}

// loads
void klib::Asm6502::lda_zp(byte p_addr) {
	emit(OP_LDA_ZP);
	emit(p_addr);
}

void klib::Asm6502::lda_imm(byte p_value) {
	emit(OP_LDA_IMM);
	emit(p_value);
}

void klib::Asm6502::lda_abs_x(const std::string& p_label, int p_offset) {
	emit(OP_LDA_ABS_X);
	dw(p_label, p_offset);
}

void klib::Asm6502::lda_abs(word p_addr) {
	emit(OP_LDA_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::lda_abs_x(word p_addr) {
	emit(OP_LDA_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::lda_abs_y(word p_addr) {
	emit(OP_LDA_ABS_Y);
	emit_word(p_addr);
}

void klib::Asm6502::lda_abs_y(const std::string& p_label, int p_offset) {
	emit(OP_LDA_ABS_Y);
	dw(p_label, p_offset);
}

void klib::Asm6502::lda_ind_y(byte p_addr) {
	emit(OP_LDA_IND_Y);
	emit(p_addr);
}

void klib::Asm6502::lda_imm_lo(const std::string& p_label) {
	emit(OP_LDA_IMM);
	m_jump_refs.push_back({ m_bytes.size(), p_label, LabelRefType::LoByte });
	emit(byte{ 0 }); // patched later
}

void klib::Asm6502::lda_imm_hi(const std::string& p_label) {
	emit(OP_LDA_IMM);
	m_jump_refs.push_back({ m_bytes.size(), p_label, LabelRefType::HiByte });
	emit(byte{ 0 }); // patched later
}

void klib::Asm6502::ldx_zp(byte p_addr) {
	emit(OP_LDX_ZP);
	emit(p_addr);
}

void klib::Asm6502::ldx_imm(byte p_value) {
	emit(OP_LDX_IMM);
	emit(p_value);
}

void klib::Asm6502::ldx_abs(word p_addr) {
	emit(OP_LDX_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::ldx_abs_y(word p_addr) {
	emit(OP_LDX_ABS_Y);
	emit_word(p_addr);
}

void klib::Asm6502::ldx_abs_y(const std::string& p_label, int p_offset) {
	emit(OP_LDX_ABS_Y);
	dw(p_label, p_offset);
}

void klib::Asm6502::ldy_imm(byte p_value) {
	emit(OP_LDY_IMM);
	emit(p_value);
}

void klib::Asm6502::ldy_zp(byte p_addr) {
	emit(OP_LDY_ZP);
	emit(p_addr);
}

void klib::Asm6502::ldy_abs(word p_addr) {
	emit(OP_LDY_ABS);
	emit_word(p_addr);
}

// virtual helper
void klib::Asm6502::lda_mem(word p_addr) {
	if (p_addr <= 0xff)
		lda_zp(static_cast<byte>(p_addr));
	else
		lda_abs(p_addr);
}

// stores
void  klib::Asm6502::sta_zp(byte p_addr) {
	emit(OP_STA_ZP);
	emit(p_addr);
}

void klib::Asm6502::sta_abs(word p_addr) {
	emit(OP_STA_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::sta_abs_x(word p_addr) {
	emit(OP_STA_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::sta_ind_y(byte p_addr) {
	emit(OP_STA_IND_Y);
	emit(p_addr);
}

void klib::Asm6502::stx_zp(byte p_addr) {
	emit(OP_STX_ZP);
	emit(p_addr);
}

void klib::Asm6502::stx_abs(word p_addr) {
	emit(OP_STX_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::sty_zp(byte p_addr) {
	emit(OP_STY_ZP);
	emit(p_addr);
}

void klib::Asm6502::sty_abs(word p_addr) {
	emit(OP_STY_ABS);
	emit_word(p_addr);
}

// virtual helper
void klib::Asm6502::sta_mem(word p_addr) {
	if (p_addr <= 0xff)
		sta_zp(static_cast<byte>(p_addr));
	else
		sta_abs(p_addr);
}

// compares
void klib::Asm6502::cmp_zp(byte p_addr) {
	emit(OP_CMP_ZP);
	emit(p_addr);
}

void klib::Asm6502::cmp_imm(byte p_value) {
	emit(OP_CMP_IMM);
	emit(p_value);
}

void klib::Asm6502::cmp_abs(word p_addr) {
	emit(OP_CMP_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::cmp_abs_x(word p_addr) {
	emit(OP_CMP_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::cmp_abs_x(const std::string& p_label, int p_offset) {
	emit(OP_CMP_ABS_X);
	dw(p_label, p_offset);
}

void klib::Asm6502::cmp_abs_y(word p_addr) {
	emit(OP_CMP_ABS_Y);
	emit_word(p_addr);
}

void klib::Asm6502::cmp_abs_y(const std::string& p_label, int p_offset) {
	emit(OP_CMP_ABS_Y);
	dw(p_label, p_offset);
}

void klib::Asm6502::cpx_imm(byte p_value) {
	emit(OP_CPX_IMM);
	emit(p_value);
}

void klib::Asm6502::cpx_abs(word p_addr) {
	emit(OP_CPX_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::cpy_imm(byte p_value) {
	emit(OP_CPY_IMM);
	emit(p_value);
}

void klib::Asm6502::cpy_abs(word p_addr) {
	emit(OP_CPY_ABS);
	emit_word(p_addr);
}

// branches
void klib::Asm6502::beq(sbyte p_offset) {
	emit(OP_BEQ);
	emit(p_offset);
}

void klib::Asm6502::bne(sbyte p_offset) {
	emit(OP_BNE);
	emit(p_offset);
}

void klib::Asm6502::bcc(sbyte p_offset) {
	emit(OP_BCC);
	emit(p_offset);
}

void klib::Asm6502::bcs(sbyte p_offset) {
	emit(OP_BCS);
	emit(p_offset);
}

void klib::Asm6502::bpl(sbyte p_offset) {
	emit(OP_BPL);
	emit(p_offset);
}

void klib::Asm6502::bmi(sbyte p_offset) {
	emit(OP_BMI);
	emit(p_offset);
}

void klib::Asm6502::bvc(sbyte p_offset) {
	emit(OP_BVC);
	emit(p_offset);
}

void klib::Asm6502::bvs(sbyte p_offset) {
	emit(OP_BVS);
	emit(p_offset);
}

void klib::Asm6502::beq(const std::string& p_label) {
	branch(OP_BEQ, p_label);
}

void klib::Asm6502::bne(const std::string& p_label) {
	branch(OP_BNE, p_label);
}

void klib::Asm6502::bcc(const std::string& p_label) {
	branch(OP_BCC, p_label);
}

void klib::Asm6502::bcs(const std::string& p_label) {
	branch(OP_BCS, p_label);
}

void klib::Asm6502::bpl(const std::string& p_label) {
	branch(OP_BPL, p_label);
}

void klib::Asm6502::bmi(const std::string& p_label) {
	branch(OP_BMI, p_label);
}

void klib::Asm6502::bvc(const std::string& p_label) {
	branch(OP_BVC, p_label);
}

void klib::Asm6502::bvs(const std::string& p_label) {
	branch(OP_BVS, p_label);
}

// logical
void klib::Asm6502::and_imm(byte p_value) {
	emit(OP_AND_IMM);
	emit(p_value);
}

void klib::Asm6502::and_zp(byte p_addr) {
	emit(OP_AND_ZP);
	emit(p_addr);
}

void klib::Asm6502::and_abs_y(word p_addr) {
	emit(OP_AND_ABS_Y);
	emit_word(p_addr);
}

void klib::Asm6502::and_abs_y(const std::string& p_label) {
	emit(OP_AND_ABS_Y);
	dw(p_label);
}

void klib::Asm6502::ora_imm(byte p_value) {
	emit(OP_ORA_IMM);
	emit(p_value);
}

void klib::Asm6502::ora_abs_y(word p_addr) {
	emit(OP_ORA_ABS_Y);
	emit_word(p_addr);
}

void klib::Asm6502::eor_imm(byte p_value) {
	emit(OP_EOR_IMM);
	emit(p_value);
}

void klib::Asm6502::bit_zp(byte p_addr) {
	emit(OP_BIT_ZP);
	emit(p_addr);
}

void klib::Asm6502::bit_abs(word p_addr) {
	emit(OP_BIT_ABS);
	emit_word(p_addr);
}

// stack
void klib::Asm6502::pha(void) {
	emit(OP_PHA);
}

void klib::Asm6502::pla(void) {
	emit(OP_PLA);
}

void klib::Asm6502::php(void) {
	emit(OP_PHP);
}

void klib::Asm6502::plp(void) {
	emit(OP_PLP);
}

// registers
void klib::Asm6502::tax(void) {
	emit(OP_TAX);
}

void klib::Asm6502::tay(void) {
	emit(OP_TAY);
}

void klib::Asm6502::tya(void) {
	emit(OP_TYA);
}

void klib::Asm6502::txa(void) {
	emit(OP_TXA);
}

void klib::Asm6502::tsx(void) {
	emit(OP_TSX);
}

// shifts
void klib::Asm6502::lsr_a(std::size_t count) {
	for (std::size_t i{ 0 }; i < count; ++i)
		emit(OP_LSR_A);
}

void klib::Asm6502::lsr_zp(byte p_addr) {
	emit(OP_LSR_ZP);
	emit(p_addr);
}

void klib::Asm6502::asl_a(std::size_t count) {
	for (std::size_t i{ 0 }; i < count; ++i)
		emit(OP_ASL_A);
}

void klib::Asm6502::asl_abs(word p_addr) {
	emit(OP_ASL_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::rol_a(void) {
	emit(OP_ROL_A);
}

void klib::Asm6502::rol_zp(byte p_addr) {
	emit(OP_ROL_ZP);
	emit(p_addr);
}

void klib::Asm6502::ror_abs(word p_addr) {
	emit(OP_ROR_ABS);
	emit_word(p_addr);
}

// math
void klib::Asm6502::inc_zp(byte p_addr) {
	emit(OP_INC_ZP);
	emit(p_addr);
}

void klib::Asm6502::inc_abs_x(word p_addr) {
	emit(OP_INC_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::inx(void) {
	emit(OP_INX);
}

void klib::Asm6502::dec_zp(byte p_addr) {
	emit(OP_DEC_ZP);
	emit(p_addr);
}

void klib::Asm6502::dec_abs_x(word p_addr) {
	emit(OP_DEC_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::adc_imm(byte p_value) {
	emit(OP_ADC_IMM);
	emit(p_value);
}

void klib::Asm6502::adc_zp(byte p_addr) {
	emit(OP_ADC_ZP);
	emit(p_addr);
}

void klib::Asm6502::adc_abs(word p_addr) {
	emit(OP_ADC_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::adc_abs_y(word p_addr) {
	emit(OP_ADC_ABS_Y);
	emit_word(p_addr);
}

void klib::Asm6502::adc_abs_y(const std::string& p_label, int p_offset) {
	emit(OP_ADC_ABS_Y);
	dw(p_label, p_offset);
}

void klib::Asm6502::adc_abs_x(word p_addr) {
	emit(OP_ADC_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::adc_abs_x(const std::string& p_label, int p_offset) {
	emit(OP_ADC_ABS_X);
	dw(p_label);
}

void klib::Asm6502::adc_ind_y(byte p_addr) {
	emit(OP_ADC_IND_Y);
	emit(p_addr);
}

void klib::Asm6502::sbc_imm(byte p_value) {
	emit(OP_SBC_IMM);
	emit(p_value);
}

void klib::Asm6502::sbc_abs(word p_addr) {
	emit(OP_SBC_ABS);
	emit_word(p_addr);
}

void klib::Asm6502::sbc_zp(byte p_addr) {
	emit(OP_SBC_ZP);
	emit(p_addr);
}

void klib::Asm6502::sbc_abs_x(word p_addr) {
	emit(OP_SBC_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::sbc_abs_y(const std::string& p_label, int p_offset) {
	emit(OP_SBC_ABS_Y);
	dw(p_label, p_offset);
}

void klib::Asm6502::sta_abs_y(word p_addr) {
	emit(OP_STA_ABS_Y);
	emit_word(p_addr);
}

void klib::Asm6502::ldy_abs_x(word p_addr) {
	emit(OP_LDY_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::ldy_abs_x(const std::string& p_label, int p_offset) {
	emit(OP_LDY_ABS_X);
	dw(p_label, p_offset);
}

void klib::Asm6502::eor_abs_x(word p_addr) {
	emit(OP_EOR_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::eor_abs_x(const std::string& p_label, int p_offset) {
	emit(OP_EOR_ABS_X);
	dw(p_label, p_offset);
}

void klib::Asm6502::and_abs_x(word p_addr) {
	emit(OP_AND_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::and_abs_x(const std::string& p_label, int p_offset) {
	emit(OP_AND_ABS_X);
	dw(p_label, p_offset);
}

void klib::Asm6502::ora_abs_x(word p_addr) {
	emit(OP_ORA_ABS_X);
	emit_word(p_addr);
}

void klib::Asm6502::ora_abs_x(const std::string& p_label, int p_offset) {
	emit(OP_ORA_ABS_X);
	dw(p_label, p_offset);
}

void klib::Asm6502::dex(void) {
	emit(OP_DEX);
}

void klib::Asm6502::dey(void) {
	emit(OP_DEY);
}

void klib::Asm6502::iny(void) {
	emit(OP_INY);
}

void klib::Asm6502::sec(void) {
	emit(OP_SEC);
}

void klib::Asm6502::clc(void) {
	emit(OP_CLC);
}

// interrupts
void klib::Asm6502::rti(void) {
	emit(OP_RTI);
}

void klib::Asm6502::cli(void) {
	emit(OP_CLI);
}

void klib::Asm6502::sei(void) {
	emit(OP_SEI);
}

// misc
void klib::Asm6502::nop(std::size_t count) {
	for (std::size_t i{ 0 }; i < count; ++i)
		emit(OP_NOP);
}

void klib::Asm6502::db(byte p_value) {
	emit(p_value);
}

void klib::Asm6502::dw(word p_word) {
	emit_word(p_word);
}

void klib::Asm6502::dw(const std::string& p_label, int p_offset) {
	m_jump_refs.push_back({ m_bytes.size(), p_label, LabelRefType::Absolute, p_offset });
	emit_word(word{ 0 }); // patched later
}

void klib::Asm6502::apply_hack(std::vector<byte>& p_rom, byte p_bank_no,
	word p_cpu_addr, word p_cpu_min_addr) const {
	const std::size_t file_offset = get_file_offset(p_bank_no, p_cpu_addr, p_cpu_min_addr);

	if (file_offset > p_rom.size() || m_bytes.size() > p_rom.size() - file_offset)
		throw std::runtime_error(std::format(
			"Hack at bank ${:02X}, CPU address ${:04X} extends beyond ROM",
			p_bank_no, p_cpu_addr));

	std::copy(m_bytes.begin(), m_bytes.end(), p_rom.begin() + file_offset);
}

std::size_t klib::Asm6502::apply_hack_noclear(std::vector<byte>& p_rom, byte p_bank_no,
	word p_cpu_addr) {
	resolve_labels(p_cpu_addr);
	std::size_t result{ size() };
	apply_hack(p_rom, p_bank_no, p_cpu_addr, get_cpu_min_addr(p_bank_no));
	return result;
}

std::size_t klib::Asm6502::apply_hack_and_clear(std::vector<byte>& p_rom, byte p_bank_no,
	word p_cpu_addr, word p_cpu_min_addr) {
	resolve_labels(p_cpu_addr);
	std::size_t result{ size() };
	apply_hack(p_rom, p_bank_no, p_cpu_addr, p_cpu_min_addr);
	clear();
	return result;
}

std::size_t klib::Asm6502::apply_hack_and_clear(std::vector<byte>& p_rom, byte p_bank_no,
	word p_cpu_addr) {
	return apply_hack_and_clear(p_rom, p_bank_no, p_cpu_addr, get_cpu_min_addr(p_bank_no));
}

// when the rom address and final runtime addresses differ
std::size_t klib::Asm6502::apply_hack_and_clear_relocated(std::vector<byte>& p_rom,
	byte p_bank_no, word p_rom_addr, word p_runtime_addr) {

	resolve_labels(p_runtime_addr);

	const std::size_t result{ size() };
	apply_hack(p_rom, p_bank_no, p_rom_addr, get_cpu_min_addr(p_bank_no));
	clear();

	return result;
}

word klib::Asm6502::apply_hack_and_clear_get_next_cpu_addr(std::vector<byte>& p_rom, byte p_bank_no,
	word p_cpu_addr) {
	const std::size_t next_addr{ static_cast<std::size_t>(p_cpu_addr) + apply_hack_and_clear(p_rom, p_bank_no, p_cpu_addr) };
	const std::size_t end_addr{ static_cast<std::size_t>(p_bank_no == 15 ? 0x10000 : 0xc000) };
	if (next_addr > end_addr)
		throw std::runtime_error("Bank overflow when installing asm routine");
	return static_cast<word>(next_addr);
}

void klib::Asm6502::apply_byte(std::vector<byte>& p_rom, byte p_byte,
	byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr) {
	p_rom.at(get_file_offset(p_bank_no, p_cpu_addr, p_cpu_min_addr)) = p_byte;
}

void klib::Asm6502::apply_byte(std::vector<byte>& p_rom, byte p_byte,
	byte p_bank_no, word p_cpu_addr) {
	apply_byte(p_rom, p_byte, p_bank_no, p_cpu_addr, get_cpu_min_addr(p_bank_no));
}

std::size_t klib::Asm6502::apply_bytes(std::vector<byte>& p_rom, const std::vector<byte>& p_bytes,
	byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr) {
	std::copy(p_bytes.begin(), p_bytes.end(), p_rom.begin() + get_file_offset(p_bank_no, p_cpu_addr, p_cpu_min_addr));

	return p_bytes.size();
}

std::size_t klib::Asm6502::apply_bytes(std::vector<byte>& p_rom, const std::vector<byte>& p_bytes,
	byte p_bank_no, word p_cpu_addr) {
	return apply_bytes(p_rom, p_bytes, p_bank_no, p_cpu_addr, get_cpu_min_addr(p_bank_no));
}

void klib::Asm6502::apply_word(std::vector<byte>& p_rom, word p_word,
	byte p_bank_no, word p_cpu_addr) {
	std::size_t file_offset{ get_file_offset(p_bank_no, p_cpu_addr) };

	p_rom.at(file_offset) = static_cast<byte>(p_word % 256);
	p_rom.at(file_offset + 1) = static_cast<byte>(p_word / 256);
}

std::size_t klib::Asm6502::apply_words(std::vector<byte>& p_rom, const std::vector<word>& p_words,
	byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr) {

	for (std::size_t i{ 0 }; i < p_words.size(); ++i)
		apply_word(p_rom, p_words[i], p_bank_no, static_cast<word>(p_cpu_addr + 2 * i));

	return 2 * p_words.size();
}

std::size_t klib::Asm6502::apply_words(std::vector<byte>& p_rom, const std::vector<word>& p_words,
	byte p_bank_no, word p_cpu_addr) {
	return apply_words(p_rom, p_words, p_bank_no, p_cpu_addr, get_cpu_min_addr(p_bank_no));
}

std::size_t klib::Asm6502::apply_words_as_split_table(std::vector<byte>& p_rom, const std::vector<word>& p_words,
	byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr) {
	std::size_t lo_offset{ get_file_offset(p_bank_no, p_cpu_addr, p_cpu_min_addr) };
	std::size_t hi_offset{ get_file_offset(p_bank_no, p_cpu_addr + static_cast<word>(p_words.size()), p_cpu_min_addr) };

	for (std::size_t i{ 0 }; i < p_words.size(); ++i) {
		p_rom.at(hi_offset + i) = static_cast<byte>(p_words[i] / 256);
		p_rom.at(lo_offset + i) = static_cast<byte>(p_words[i] % 256);
	}

	return 2 * p_words.size();
}

std::size_t klib::Asm6502::apply_words_as_split_table(std::vector<byte>& p_rom, const std::vector<word>& p_words,
	byte p_bank_no, word p_cpu_addr) {
	return apply_words_as_split_table(p_rom, p_words, p_bank_no, p_cpu_addr, get_cpu_min_addr(p_bank_no));
}

word klib::Asm6502::read_word(const std::vector<byte>& p_rom, std::size_t p_file_offset) {
	return static_cast<word>(p_rom.at(p_file_offset) | p_rom.at(p_file_offset + 1) << 8);
}

word klib::Asm6502::read_word(const std::vector<byte>& p_rom, byte p_bank_no, word p_cpu_addr) {
	return read_word(p_rom, get_file_offset(p_bank_no, p_cpu_addr));
}

void klib::Asm6502::lda_zp_x(byte p_addr) {
	emit(byte{ 0xb5 });
	emit(p_addr);
}

void klib::Asm6502::inc_zp_x(byte p_addr) {
	emit(byte{ 0xf6 });
	emit(p_addr);
}

void klib::Asm6502::dec_zp_x(byte p_addr) {
	emit(byte{ 0xd6 });
	emit(p_addr);
}
