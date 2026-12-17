# libflex
Flex decoding library

## Receive Payloads

`interpret_message()` expects a different payload in each state:

| State | Payload |
|---|---|
| `FLEX_STATE_WAIT_FOR_RX` | The 8 bytes of sync 1 after bit sync: the two sync words and the frame information word |
| `FLEX_STATE_2FSK_RX` | The raw bits after sync B: C-bar (`0x12 0x7B`), optionally preceded by the last byte of sync B (`0x55`), then the frame (`RX_LENGTH_1600BPS` / `RX_LENGTH_3200BPS` bytes) |
| `FLEX_STATE_4FSK_RX` | The demodulated frame from `flex_4fsk_sync()`, starting with block 0 and without C-bar (704 bytes at 3200 bps, `RX_LENGTH_6400BPS` at 6400 bps) |

### 4-FSK

4-FSK frames are received as AX5043 raw soft bits (big-endian `int16_t`, one per symbol) and demodulated in software. `flex_4fsk_sync()` fits the channel estimate to C-bar and seeds the equalizer with it, so:

- C-bar must begin within the first 8 samples passed to `flex_4fsk_sync()`. Discard the earlier part of sync 2 before calling it.
- The channel estimate assumes C-bar was received without symbol errors.
- `flex_4fsk_sync()` returns 0 if the channel estimate is unusable, for example when no C-bar is present.
- If the frame's samples arrive in chunks, continue with `handle_4fsk_rx()`.

## Configuration

### Callbacks

Decoded messages and related data are exchanged through callbacks registered at runtime. The callbacks are global to the library.

| Registration function | Callback | Behavior |
|---|---|---|
| `flex_decoder_register_enqueue_func()` | `enqueue_func_t` | Called once for each decoded message with the radio ID, capcode, timestamp, format, length, and message buffer. For alphanumeric, numeric, and short messages, the length includes a terminating NUL. The callback must return nonzero: a zero return trips an `assert()`. If no callback is registered, messages are dropped. |
| `flex_decoder_register_addr_filter_func()` | `addr_filter_func_t` | Called with each capcode before its message is decoded. Return `true` to accept the message or `false` to skip it. If no filter is registered, all messages are accepted. |
| `flex_decoder_register_timestamp_function()` | `timestamp_func_t` | Called to fill in the `pager_time_t` timestamp of each message. The return value is ignored. If no function is registered, timestamps are zero. |

`flex_payload_t.radio_id` is passed through to the enqueue callback, so one set of callbacks can serve several radios.

### Compile-Time Options

| Macro | Default | Defined in | Effect |
|---|---|---|---|
| `FLEX_4FSK_DC_TRACKING` | `1` | `flex_decoder.h` | Decision-directed tracking of the DC offset during 4-FSK demodulation. Set to `0` to freeze the offset at the estimate made from C-bar. |
| `DFE_DC_TRACKING_SHIFT` | `6` | `flex_4fsk_demod.c` | Loop gain of the DC tracker, as a right shift. The loop time constant is 2^shift symbols. |
| `DEBUG` | Undefined | Build flags | Enables diagnostic output through `printf()` in the decoder. |
| `NDEBUG` | Undefined | Build flags | Standard C: disables the decoder's `assert()` checks, including the check on the enqueue callback's return value. |

Define these with the build's C flags, for example `meson setup buildresults -Dc_args=-DFLEX_4FSK_DC_TRACKING=0`.

When `DEBUG` is defined, these per-file switches select additional output. They are set by editing the source file:

| Switch | File | Default | Output |
|---|---|---|---|
| `DEBUG_BIW` | `flex_decoder_biw.c` | Enabled | Raw BIWs and BCH repairs |
| `DEBUG_FIW` | `flex_decoder_fiw.c` | Enabled | Decoded frame information words |
| `DEBUG_ADDRESS` | `flex_decoder_vectors.c` | Disabled | Address decoding |
| `DEBUG_DECODING` | `flex_decoder_vectors.c` | Disabled | Vector types and message locations |
| `DEBUG_VALIDATION_CHECKS` | `flex_decoder_validation.c`, `flex_decoder_blocks.c` | Disabled | BCH and checksum validation |
| `DEBUG_RESYNC` | `flex_decoder_sync.c` | Disabled | Resync frames |

### Fixed Limits

| Constant | Value | Defined in | Meaning |
|---|---|---|---|
| `MAX_FLEX_MSG_BUF_LEN` | 128 | `flex_types.h` | Size of the decoded message buffer passed to the enqueue callback. Longer messages are truncated: text messages to 127 characters plus the terminating NUL, binary messages to 128 bytes. |
| `RX_LENGTH_1600BPS` | 354 | `flex_defs.h` | 2-FSK 1600 bps payload, including C-bar |
| `RX_LENGTH_3200BPS` | 707 | `flex_defs.h` | 2-FSK 3200 bps payload, including the last sync B byte and C-bar |
| `RX_LENGTH_6400BPS` | 1408 | `flex_defs.h` | 4-FSK 6400 bps frame, without C-bar |

### Build Options

| Meson option | Default | Effect |
|---|---|---|
| `enable-werror` | `false` | Treat compiler warnings as errors |
| `enable-pedantic-error` | `false` | Turn pedantic warnings into errors |
