#ifndef FLEX_TYPES_H_
#define FLEX_TYPES_H_

#include <stdbool.h>
#include <stdint.h>

#include "pager_time.h"

#define MAX_FLEX_MSG_BUF_LEN 128

/***************
 * Enumerations *
 ***************/

typedef enum
{
	FLEX_FORMAT_SHORT,
	FLEX_FORMAT_NUMERIC,
	FLEX_FORMAT_ALPHANUMERIC,
	FLEX_FORMAT_BINARY,
	FLEX_FORMAT_MAX
} flex_supported_format_e;

typedef enum
{
	VECTOR_SECURE = 0,
	VECTOR_INSTRUCTION,
	VECTOR_SHORT,
	VECTOR_NUMERIC,
	VECTOR_NUMERIC_FORMAT,
	VECTOR_ALPHA,
	VECTOR_HEX,
	VECTOR_NUMERIC_NO,
	VECTOR_NULL = 0xFF
} flex_vector_e;

typedef enum
{
	ADDR_IDLE1 = 0,
	ADDR_LONG1,
	ADDR_SHORT,
	ADDR_INFO_SVC,
	ADDR_NETWORKID,
	ADDR_TEMPORARY,
	ADDR_RESERVED,
	ADDR_LONG2,
	ADDR_IDLE2,
} flex_addr_type_e;

typedef enum
{
	TASK_NONE = 0,
	TASK_VALIDATE_CHECKSUM = (1 << 0),
	TASK_REPAIR_1 = (1 << 1),
	TASK_REPAIR_2 = (1 << 2),
	/// Combined: validate BCH and attempt two-bit repair
	TASK_VALIDATE_AND_REPAIR_2 = (TASK_VALIDATE_CHECKSUM | TASK_REPAIR_2),
	/// Combined: attempt both one-bit and two-bit repair
	TASK_REPAIR_BOTH = (TASK_REPAIR_1 | TASK_REPAIR_2),
} flex_val_task_t;

typedef enum
{
	VALIDATE_FAIL = 0,
	VALIDATE_PASS,
	VALIDATE_REPAIRED_1,
	VALIDATE_REPAIRED_2,
} flex_val_result_t;

typedef enum
{
	FLEX_STATE_PREPARE_FOR_RX = 0,
	FLEX_STATE_WAIT_FOR_RX,
	FLEX_STATE_2FSK_PREPARE_RX_AT_1600_BPS,
	FLEX_STATE_2FSK_PREPARE_RX_AT_3200_BPS,
	FLEX_STATE_2FSK_RX,
	FLEX_STATE_4FSK_PREPARE_RX_3200_BPS,
	FLEX_STATE_4FSK_PREPARE_RX_6400_BPS,
	FLEX_STATE_4FSK_RX,
	FLEX_STATE_MAX,
} flex_state_t;

typedef enum
{
	FLEX_MODE_2FSK_1600BPS = 0,
	FLEX_MODE_2FSK_3200BPS,
	FLEX_MODE_4FSK_3200BPS,
	FLEX_MODE_4FSK_6400BPS,
	FLEX_MODE_RESYNC,
	FLEX_MODE_MAX,
} flex_mode_t;

/********************
 * Function Pointers *
 ********************/

/// Optional user-supplied step for filtering incoming addresses.
/// @returns true if address should be accepted, false if it should be rejected.
typedef bool (*addr_filter_func_t)(uint32_t /*address */);

/// TODO: Document
typedef bool (*timestamp_func_t)(pager_time_t* /*pager_time*/);

/// Optional user-supplied step for adding the incoming message to a queue for
/// processing by the application.
/// TODO: finish documenting
typedef uint8_t (*enqueue_func_t)(uint8_t /*radio id*/, uint32_t /* address */,
								  pager_time_t /*timestamp*/, flex_supported_format_e /*format*/,
								  uint8_t /*length*/, uint8_t* /*message*/);
/*************
 * Structures *
 *************/

// mapping struct. A mapping like this is created for a short instruction vector
typedef struct
{
	uint8_t tempaddress;
	uint32_t* addressp;
	uint8_t addresscount;
	uint8_t frame;
} flex_mapping_t;

// alpha/hex/binary/secure/short-instruction vector
typedef struct
{
	uint8_t length;
	uint8_t start;
	uint32_t address;
	uint8_t addresstype;
	uint8_t tempaddr;
	uint8_t tempframe;
	uint8_t type;
} flex_vector_t;

// struct to hold the decoded alpha-message header information
typedef struct
{
	uint16_t fragmentcheck;
	uint8_t continued;
	uint8_t fragmentnumber;
	uint8_t messagenumber;
	uint8_t retrieval;
	uint8_t maildrop;
	uint8_t signature;
	uint32_t word;
} flex_alpha_msg_header_t;

typedef struct
{
	uint32_t* addresspointer;
	uint8_t addresscount;
} flex_address_list_t;

// message struct, holds an entire message
typedef struct
{
	uint32_t primaryaddresss;
	char* messagep;
	uint16_t messagelength;
	uint8_t messageno;
	uint8_t signature;
	uint8_t sigtemp;
	uint8_t timeout;
	uint8_t iscomplete;
	uint8_t location;
	flex_address_list_t addr_list;
} flex_msg_t;

typedef struct
{
	/// Tracks the frequency offset during 4-FSK reception
	int16_t offset;
	/// Shift register used to hold detected bits
	uint8_t shift_reg;
	/// Counts the dibits in the shift register
	uint8_t count;
	/// Used to delay the received samples (to get access to the "future" sample)
	int16_t sample;
	/// Two forward coefficients
	int16_t dfe_f[2];
	/// Table of backward coefficients multipled by the decided symbol
	int32_t dfe_b[4];
	// Channel State Information
	int16_t csi[4];
} dfe_t;

typedef struct __attribute__((packed))
{
	uint8_t checksum : 4; // TODO: remove- We aren't storing checksum
	uint8_t cycle : 4; // 0 to 14
	uint8_t frame : 7; // 0 to 127
	uint8_t reserved : 1;
	uint8_t repeat : 1;
	uint8_t traffic : 4; // r = 1 : repeat format on t0-3
						 // r = 0 : low traffic per phase
	uint16_t crc : 10; // TODO: remove- We aren't storing CRC
	uint8_t parity : 1; // TODO: remove- We aren't storing parity
} flex_fiw_t;

typedef struct __attribute__((packed))
{
	uint8_t priority; // number of priority addresses at the start of addr field
	uint8_t eob_info; // Indicates the start of the first address: (a1-a0)+1 (1-4)
					  // and the presence of up to 3 extended BIW words
	/*
	 * If the 'end of block info'-value is larger than 1, one or more extended BIW words are
	 * present in the block. These extended BIW words are used for extended system information
	 * and FLEX time information.
	 */
	uint8_t address_start;
	uint8_t vector_start;
	uint8_t carry_on; // indicating information for addresses pager will follow in the next
					  // X frames. I.e. you need to stay awake and receive more.
	uint8_t sys_frame_collapse; // 2^n collapse
								// 0: all frames received
								// 7: 1 out of 128 will be received
								// Indicates the number of high order frame number bits to be masked
} flex_biw_t;

typedef struct
{
	uint32_t word[8];
	uint8_t checksum;
} flex_block_t;

typedef struct
{
	flex_fiw_t fiw;
	flex_biw_t biw;
	flex_block_t blocks[11]; // 11 blocks per frame!
	uint8_t radio_id; // for tracking purposes
} flex_frame_t;

typedef struct
{
	uint8_t radio_id;
	flex_mode_t mode;
	dfe_t dfe;
	flex_frame_t frame;
	bool frame_valid;
} flex_payload_t;

typedef struct
{
	uint32_t addr;
	uint16_t length;
	flex_supported_format_e format;
	pager_time_t timestamp;
	uint8_t buffer[MAX_FLEX_MSG_BUF_LEN];
} flex_parsed_msg_t;

#endif // FLEX_TYPES_H_
