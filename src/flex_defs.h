#ifndef FLEX_DEFS_H_
#define FLEX_DEFS_H_

#define FLEX_SYNC_A11 0x78f3
#define FLEX_SYNC_A12 0x84e7
#define FLEX_SYNC_A13 0x4f97
#define FLEX_SYNC_A14 0x215f
#define FLEX_SYNC_A2 0x5939
#define FLEX_SYNC_A2REV 0x9C9A // A6C6??? 6C6A?
#define FLEX_SYNC_ARESYNC 0xcb20
#define FLEX_SYNC_C 0xed84
#define FLEX_SYNC_CREV 0x21b7 // 127b?

#define BYTES_TO_ADVANCE_PER_BLOCK_1600BPS 32 // each block = 8 words * 32 bits
#define BYTES_TO_ADVANCE_PER_BLOCK_3200BPS 64 // each block = 16 words * 32 bits
#define BYTES_TO_ADVANCE_PER_BLOCK_6400BPS 128 // each block = 32 words * 32 bits

#define FLEX_MATCH1_PATTERN 0x5555
#define FLEX_MATCH0_A_PATTERN (0xAAAA0000 | FLEX_SYNC_A2REV)
#define FLEX_MATCH0_C_PATTERN ((0xA << 28) | (FLEX_SYNC_CREV << 12) | 0x0AAA)
#define FLEX_MATCH0_C_3200BPS_PATTERN ((0xAAAA << 16) | (FLEX_SYNC_CREV))

// Binary values
#define FLEX_SHORT_ADDRESS_MIN 0x8001 // first valid address for short address mode
#define FLEX_SHORT_ADDRESS_MAX 0x1F27FF // last valid address for short address mode
#define FLEX_SHORT_ADDRESS_CAPCODE_MIN 1
#define FLEX_SHORT_ADDRESS_CAPCODE_MAX 2100224

#define FLEX_LONG_ADDRESS_CHECK_FIELD (0x1F << 11)

#define FLEX_LONG_ADDRESS_0_MIN
#define FLEX_LONG_ADDRESS_0_MAX
#define FLEX_LONG_ADDRESS_1_MIN
#define FLEX_LONG_ADDRESS_1_MAX
#define FLEX_LONG_ADDRESS_CAPCODE_MIN 2100225
#define FLEX_LONG_ADDRESS_CAPCODE_MAX 999999999

#define SHORT_CAPCODE_CONVERSION 32768
#define LONG_CAPCODE_CONVERSION 2068480 // Patent says: 2067456, but that math doesn't work

// 1600 bps Bytes: 2 bytes for C-bar, Flex data is: 11 blocks * 8x32 bit words (256 bits = 32 bytes)
#define RX_LENGTH_1600BPS 354
// 3200 bps Bytes: 1 byte for leftover sync B + 2 bytes for C-bar, Flex data is: 11 blocks * 16x32
// bit words (512 bits = 64 bytes)
#define RX_LENGTH_3200BPS 707
// 3200 bps Bytes: No C-bar, Flex data is: 11 blocks * 16x32 bit words (512 bits = 64 bytes)
#define RX_LENGTH_4FSK_3200BPS 704
// 6400 bps Bytes: No C-bar, Flex data is: 11 blocks * 32x32 bit words (1024 bits = 128 bytes)
#define RX_LENGTH_6400BPS 1408

#define FSK4_SYNC_BYTES_3200BPS (2 * 12 * 2) // Pulled from AXSem Example
#define FSK4_SYNC_BYTES_6400BPS ((2 * 32 - 6) * 2) // Pulled from AXSem Example

#endif // FLEX_DEFS_H_
