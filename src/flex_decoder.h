#ifndef FLEX_DECODER_H_
#define FLEX_DECODER_H_

#include "flex_types.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// Reverses the bit order of the low 8 bits of x
#define REVERSE_BITS_8(x)                                                                        \
	((uint8_t)((((uint64_t)(uint8_t)(x) * 0x80200802ULL) & 0x0884422110ULL) * 0x0101010101ULL >> \
			   32))
#define SWAP_ENDIAN_16(x) ((x >> 8) & 0xff) | ((x & 0xff) << 8)
#define SWAP_ENDIAN_32(x) \
	(((x >> 24) & 0xff) | ((x << 8) & 0xff0000) | ((x >> 8) & 0xff00) | ((x << 24) & 0xff000000))

uint32_t reverse_bits_32(uint32_t input);
uint32_t count_set_bits(uint32_t input);
/// Returns a pointer to a word in the frame, counting across blocks. Words past the end of the
/// frame read as zero.
uint32_t* getWord(flex_frame_t* frame, unsigned word);

/**
 * Raw Synchronization
 */

flex_state_t check_sync_a1(flex_payload_t* flex_payload, uint16_t value);

/**
 * 4-FSK Demodulation
 */

/// Correlates 8 conditioned samples, starting at p, with C-bar (inverted sync C) as 4-level
/// symbols. The result peaks when p points to the first C-bar symbol.
int flex_invc_correlator(const int16_t* p);

/// Finds the symbol timing: the offset (0-7, in samples) of the first C-bar symbol, chosen as the
/// offset with the best C-bar correlation. C-bar must begin within the first 8 samples. An offset
/// is always returned, even if there is no C-bar; check the resulting CSI with csi_is_valid().
/// payload must hold at least 15 conditioned (int16_t) samples.
unsigned sync_4fsk_find_peak(const uint8_t* payload, size_t len);

/// Converts len bytes of AX5043 big-endian soft samples into host int16_t values (scaled >> 2).
/// May be done in place (payload == decoded). len must be even.
void condition_data_4fsk(uint8_t* payload, size_t len, uint8_t* decoded);

/// Computes the channel state information by multiplying 6 received C-bar symbols with a
/// previously-derived matrix. p must point to the second C-bar symbol (one past the offset from
/// sync_4fsk_find_peak()), and the symbols are assumed to be free of symbol errors. csi[1] is the
/// main tap, csi[0]/csi[2] the ISI taps, and csi[3] the DC offset.
void csi_compute(int16_t csi[4], const int16_t* p);

/// Checks that the channel state information describes a usable channel. A failed C-bar
/// sync produces CSI that fails this check.
bool csi_is_valid(const int16_t csi[4]);

/// Computes the DFE coefficients (dfe_f, dfe_b) from the channel state information
void dfe_compute_coeff(dfe_t* dfe);

/// Set to 0 to disable decision-directed DC offset tracking in dfe_compute(). The DC offset is
/// then frozen at the csi[3] estimate made from C-bar.
#ifndef FLEX_4FSK_DC_TRACKING
#define FLEX_4FSK_DC_TRACKING 1
#endif

/// Feeds one (DC-corrected) sample into the DFE, shifting the decided dibit for the
/// previous sample into dfe->shift_reg and incrementing dfe->count. With
/// FLEX_4FSK_DC_TRACKING, the residual DC offset left after subtracting csi[3] is tracked in
/// dfe->offset.
void dfe_compute(dfe_t* dfe, int16_t sample);

/**
 * FSK Decoding to Blocks
 */
uint32_t get_flex_word(const uint8_t* payload, uint8_t word_position, flex_mode_t mode,
					   uint8_t phase);
void convert_to_blocks(const uint8_t* payload, size_t len, flex_mode_t mode, flex_frame_t* frame,
					   uint8_t phase);
void validate_blocks(flex_frame_t* frame);

/**
 * Validation
 */
bool validateBCH(uint32_t input);
bool validateMotorolaChecksum(uint32_t word);
void validate_single_block(flex_block_t* block);
flex_val_result_t validateWord(uint32_t* word, flex_val_task_t task);
flex_val_result_t validateNonBCHWord(uint32_t* word, flex_val_task_t);
flex_val_result_t attempt_repair(uint32_t* word, flex_val_task_t task);
flex_val_result_t attempt_repair_nonBCH(uint32_t* word, flex_val_task_t task);
uint32_t recreate_crc(uint32_t input);

/**
 * FIW Processing
 */
flex_state_t process_fiw(uint32_t fiw_raw, flex_frame_t* frame, flex_state_t next_state);

/**
 * Block & Vector Processing
 */
bool check_for_idle_block(flex_frame_t* frame, uint8_t block);
void find_all_non_instruction_vectors(flex_frame_t* frame);
flex_vector_t decodeVector(flex_frame_t* frame, uint32_t vector_start, uint32_t address);
uint32_t decodeAddress(flex_frame_t* frame, uint8_t address_start);
uint32_t shortBinaryToCapcode(uint32_t address);
uint32_t longBinaryToCapcode(uint32_t addr1, uint32_t addr2);
bool checkForLongAddress(flex_frame_t* frame, uint8_t addr_pos);
bool isAddressLong(uint32_t address_decoded);
flex_alpha_msg_header_t decode_alpha_header(uint32_t first_word, uint32_t second_word);
void decode_alpha_msg(flex_frame_t* frame, flex_alpha_msg_header_t* hdr, uint8_t start,
					  uint8_t length, flex_parsed_msg_t* msg);
void decode_numeric_msg(flex_frame_t* frame, flex_vector_t* vec, uint8_t vec_index,
						flex_parsed_msg_t* msg);
void decode_tone_msg(flex_frame_t* frame, flex_vector_t* vec, uint8_t vec_index,
					 flex_parsed_msg_t* msg);
void decode_binary_msg(flex_frame_t* frame, flex_vector_t* vec, uint8_t vec_index,
					   flex_parsed_msg_t* msg);

/**
 * BIW Procssing
 */
bool process_biw(uint32_t biw_raw, flex_frame_t* frame);
void process_biw_extra(uint32_t biw_raw);
void parse_for_additional_biws(flex_frame_t* frame);

/**
 * Handler Registration
 */
void register_timestamp_function(timestamp_func_t func);
void register_enqueue_func(enqueue_func_t func);

/// Register an implementation for the optional address filtering function.
/// @param func The function to call when filtering incoming addresses.
/// 	@note To clear the function, pass NULL.
void register_addr_filter_func(addr_filter_func_t func);

/*
 *   For reference, FLEX header order
 *   5555183.
 *       BS1         A1        B        ~A1      FIW       BS2       C        ~BS2      ~C     First
 *block
 *    +---------+---------+---------+---------+---------+--------+---------+--------+---------++---------+
 *    | 32 bits | 32 bits | 16 bits | 32 bits | 32 bits | 4 bits | 16 bits | 4 bits | 16 bits ||
 *BLOCK 0 |
 *    +---------+---------+---------+---------+---------+--------+---------+--------+---------++---------+
 *           SYNCED          SYNC_B SYNC_NOT_A1  FIW     SYNC_BS2  SYNC_C  SYNC_NOT_BS2 SYNC_NOT_C
 *
 * Block 0 first word: BIW word, with up to 3 optional additional BIWs.
 * Address field: starts directly after BIWs,
 *	consist of short addresses (1 word), long addresses (2 words).
 *	Addresses which are limited to tone only operaton should be placed at the end of teh list -
 *	no associated vector is required.
 *	Priority addresses at beginning.
 * Vector field: starts at the location indicated in the BIW word, maintains a 1:1 relationship with
 *	the addr field. Vector word points to the start word of the associated message and indicates the
 *	message length in code words.
 * Message field: contains messagesords specified by vector field
 * Idle blocks: Unused blocks should be filled with alternating 1's and 0's: 0xAA
 */

#endif // FLEX_DECODER_H_
