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
