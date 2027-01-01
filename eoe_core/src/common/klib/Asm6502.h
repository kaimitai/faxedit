#ifndef KLIB_ASM6502_H
#define KLIB_ASM6502_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

using byte = std::uint8_t;
using sbyte = std::int8_t;
using word = std::uint16_t;

namespace klib {

	struct RomAddress {
		byte Bank;
		word CpuAddr;
	};

	class Asm6502 {

		struct BranchRef {
			std::size_t offset;
			std::string label;
		};

		enum class LabelRefType { Absolute, LoByte, HiByte };

		// A JMP whose target is a label rather than a literal address; the
		// operand is patched once every label position is known.
		struct LabelRef {
			std::size_t offset;
			std::string label;
			LabelRefType type{ LabelRefType::Absolute };
			int address_offset{ 0 };
		};

		std::vector<byte> m_bytes;
		std::unordered_map<std::string, std::size_t> m_labels;
		std::vector<BranchRef> m_branch_refs;
		std::vector<LabelRef> m_jump_refs; // absolute label operands (jmp/jsr/lda)

		void emit(byte p_byte);
		void emit(sbyte p_byte);
		void emit_word(word p_word);
		void resolve_labels(word p_base_cpu_addr);
		void branch(byte p_opcode, const std::string& p_label);

		void apply_hack(std::vector<byte>& p_rom, byte p_bank_no,
			word p_cpu_addr, word p_cpu_min_addr) const;

	public:
		Asm6502(void) = default;
		const std::vector<byte>& bytes(void) const;
		std::size_t size(void) const;
		static std::size_t get_file_offset(byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr);
		static std::size_t get_file_offset(byte p_bank_no, word p_cpu_addr);
		static RomAddress get_rom_address(std::size_t p_file_offset);
		static word get_cpu_min_addr(byte p_bank_no);
		void label(const std::string& p_name);

		void clear(void);
		std::size_t apply_hack_noclear(std::vector<byte>& p_rom, byte p_bank_no,
			word p_cpu_addr);
		std::size_t apply_hack_and_clear(std::vector<byte>& p_rom, byte p_bank_no,
			word p_cpu_addr, word p_cpu_min_addr);
		std::size_t apply_hack_and_clear(std::vector<byte>& p_rom, byte p_bank_no,
			word p_cpu_addr);
		std::size_t apply_hack_and_clear_relocated(std::vector<byte>& p_rom,
			byte p_bank_no, word p_rom_addr, word p_runtime_addr);
		word apply_hack_and_clear_get_next_cpu_addr(std::vector<byte>& p_rom, byte p_bank_no,
			word p_cpu_addr);
		static void apply_byte(std::vector<byte>& p_rom, byte p_byte,
			byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr);
		static void apply_byte(std::vector<byte>& p_rom, byte p_byte,
			byte p_bank_no, word p_cpu_addr);
		static std::size_t apply_bytes(std::vector<byte>& p_rom, const std::vector<byte>& p_bytes,
			byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr);
		static std::size_t apply_bytes(std::vector<byte>& p_rom, const std::vector<byte>& p_bytes,
			byte p_bank_no, word p_cpu_addr);

		static void apply_word(std::vector<byte>& p_rom, word p_word,
			byte p_bank_no, word p_cpu_addr);
		static std::size_t apply_words(std::vector<byte>& p_rom, const std::vector<word>& p_words,
			byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr);
		static std::size_t apply_words(std::vector<byte>& p_rom, const std::vector<word>& p_words,
			byte p_bank_no, word p_cpu_addr);
		static std::size_t apply_words_as_split_table(std::vector<byte>& p_rom, const std::vector<word>& p_words,
			byte p_bank_no, word p_cpu_addr, word p_cpu_min_addr);
		static std::size_t apply_words_as_split_table(std::vector<byte>& p_rom, const std::vector<word>& p_words,
			byte p_bank_no, word p_cpu_addr);

		static word read_word(const std::vector<byte>& p_rom, std::size_t p_file_offset);
		static word read_word(const std::vector<byte>& p_rom, byte p_bank_no, word p_cpu_addr);

		// jumps and calls
		void jmp(word p_addr);
		void jmp(const std::string& p_label);
		void jmp_ind(word p_addr);
		void jsr(word p_addr);
		void jsr(const std::string& p_label);
		void lda_abs(const std::string& p_label);
		void lda_abs_x(const std::string& p_label, int p_offset = 0);
		void ora_abs(word p_addr);
		void ora_abs(const std::string& p_label);
		void ora_zp(byte p_addr);
		void eor_zp(byte p_addr);
		void inc_abs(word p_addr);
		void dec_abs(word p_addr);
		std::size_t label_position(const std::string& p_name) const;
		word label_addr(const std::string& p_name, word p_base_cpu_addr) const;
		void rts(void);

		// loads
		void lda_zp(byte p_addr);
		void dec_zp_x(byte p_addr);
		void inc_zp_x(byte p_addr);
		void lda_zp_x(byte p_addr);
		void lda_imm(byte p_value);
		void lda_abs(word p_addr);
		void lda_abs_x(word p_addr);
		void lda_abs_y(word p_addr);
		void lda_abs_y(const std::string& p_label, int p_offset = 0);
		void lda_ind_y(byte p_addr);
		void lda_imm_lo(const std::string& p_label);
		void lda_imm_hi(const std::string& p_label);
		void ldx_zp(byte p_addr);
		void ldx_imm(byte p_value);
		void ldx_abs(word p_addr);
		void ldx_abs_y(word p_addr);
		void ldx_abs_y(const std::string& p_label, int p_offset = 0);
		void ldy_imm(byte p_value);
		void ldy_zp(byte p_value);
		void ldy_abs(word p_addr);
		// virtual helper
		void lda_mem(word p_addr);

		// stores
		void sta_zp(byte p_addr);
		void sta_abs(word p_addr);
		void sta_abs_x(word p_addr);
		void sta_ind_y(byte p_addr);
		void stx_zp(byte p_addr);
		void stx_abs(word p_addr);
		void sty_zp(byte p_addr);
		void sty_abs(word p_addr);
		// virtual helper
		void sta_mem(word p_addr);

		// compares
		void cmp_zp(byte p_addr);
		void cmp_imm(byte p_value);
		void cmp_abs(word p_addr);
		void cmp_abs_x(word p_addr);
		void cmp_abs_x(const std::string& p_label, int p_offset = 0);
		void cmp_abs_y(word p_addr);
		void cmp_abs_y(const std::string& p_label, int p_offset = 0);
		void cpx_imm(byte p_value);
		void cpx_abs(word p_addr);
		void cpy_imm(byte p_value);
		void cpy_abs(word p_addr);

		// branches
		void beq(sbyte p_offset);
		void bne(sbyte p_offset);
		void bcc(sbyte p_offset);
		void bcs(sbyte p_offset);
		void bpl(sbyte p_offset);
		void bmi(sbyte p_offset);
		void bvc(sbyte p_offset);
		void bvs(sbyte p_offset);
		void beq(const std::string& p_label);
		void bne(const std::string& p_label);
		void bcc(const std::string& p_label);
		void bcs(const std::string& p_label);
		void bpl(const std::string& p_label);
		void bmi(const std::string& p_label);
		void bvc(const std::string& p_label);
		void bvs(const std::string& p_label);

		// logic
		void and_imm(byte p_value);
		void and_zp(byte p_addr);
		void and_abs_y(word p_addr);
		void and_abs_y(const std::string& p_label);
		void ora_imm(byte p_value);
		void ora_abs_y(word p_addr);
		void eor_imm(byte p_value);
		void bit_zp(byte p_addr);
		void bit_abs(word p_addr);

		// stack
		void pha(void);
		void pla(void);
		void php(void);
		void plp(void);

		// registers
		void tax(void);
		void tay(void);
		void tya(void);
		void txa(void);
		void tsx(void);

		//shifts
		void lsr_a(std::size_t count = 1);
		void lsr_zp(byte p_addr);
		void asl_a(std::size_t count = 1);
		void asl_abs(word p_addr);
		void rol_a(void);
		void rol_zp(byte p_addr);
		void ror_abs(word p_addr);

		// math
		void inc_zp(byte p_addr);
		void inc_abs_x(word p_addr);
		void inx(void);
		void dec_zp(byte p_addr);
		void dec_abs_x(word p_addr);
		void adc_imm(byte p_value);
		void adc_zp(byte p_addr);
		void adc_abs(word p_addr);
		void adc_abs_y(word p_addr);
		void adc_abs_y(const std::string& p_label, int p_offset = 0);
		void adc_abs_x(word p_addr);
		void adc_abs_x(const std::string& p_label, int p_offset = 0);
		void adc_ind_y(byte p_addr);
		void sbc_imm(byte p_value);
		void sbc_abs(word p_addr);
		void sbc_zp(byte p_addr);
		void sbc_abs_x(word p_addr);
		void sbc_abs_y(const std::string& p_label, int p_offset = 0);
		void sta_abs_y(word p_addr);
		void ldy_abs_x(word p_addr);
		void ldy_abs_x(const std::string& p_label, int p_offset = 0);
		void eor_abs_x(word p_addr);
		void eor_abs_x(const std::string& p_label, int p_offset = 0);
		void and_abs_x(word p_addr);
		void and_abs_x(const std::string& p_label, int p_offset = 0);
		void ora_abs_x(word p_addr);
		void ora_abs_x(const std::string& p_label, int p_offset = 0);
		void dex(void);
		void dey(void);
		void iny(void);
		void sec(void);
		void clc(void);

		// interrupts
		void rti(void);
		void cli(void);
		void sei(void);

		// misc
		void nop(std::size_t count = 1);
		void db(byte p_value);
		void dw(word p_word);
		void dw(const std::string& p_label, int p_offset = 0);
	};

}

#endif
