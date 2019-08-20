#ifndef FLEX_DECODER_H_
#define FLEX_DECODER_H_

#include "flex_types.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define REVERSE_BITS_8(x) (((x * 0x80200802ULL) & 0x0884422110ULL) * 0x0101010101ULL >> 32)
#define SWAP_ENDIAN_16(x) ((x >> 8) & 0xff) | ((x & 0xff) << 8)
#define SWAP_ENDIAN_32(x) \
	(((x >> 24) & 0xff) | ((x << 8) & 0xff0000) | ((x >> 8) & 0xff00) | ((x << 24) & 0xff000000))

/// Computes the DFE coefficients (dfe_f, dfe_b) from thee channel state information
void dfe_compute_coeff(dfe_t* dfe);

/// Computes the decision point variable from the input sample
void dfe_compute(dfe_t* dfe, int16_t sample);

/// Computes the channel state information by multiplying the received inverted Sync C sequence
/// with a previously-derived matrix
void csi_compute(int16_t csi[4], const int16_t* p);

bool process_biw(uint32_t biw_raw, flex_frame_t* frame);
flex_state_t process_fiw(uint32_t fiw_raw, flex_frame_t* frame, flex_state_t next_state);
void parse_for_additional_biws(flex_frame_t* frame);

void convert_to_blocks(const uint8_t* payload, size_t len, flex_mode_t mode, flex_frame_t* frame);
void validate_blocks(flex_frame_t* frame);
bool check_for_idle_block(flex_frame_t* frame, uint8_t block);

void find_all_non_instruction_vectors(flex_frame_t* frame);

unsigned sync_4fsk_find_peak(const uint8_t* payload, size_t len);
void condition_data_4fsk(uint8_t* payload, size_t len, uint8_t* decoded);

void register_timestamp_function(timestamp_func_t func);
void register_enqueue_func(enqueue_func_t func);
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
