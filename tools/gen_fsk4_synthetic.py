#!/usr/bin/env python3
"""Generate synthetic 4-FSK 3200 bps soft-sample test vectors for libflex.

Source frames are real over-the-air 2-FSK 3200 bps captures from test/data/fsk2_3200.c.
At 3200 bps, libflex consumes an interleaved phase A/B bit stream (see get_flex_word()),
and a 4-FSK 3200 bps symbol carries one phase A bit (MSB) and one phase B bit (LSB).
Re-modulating the 2-FSK bit stream as 4-level symbols produces a 4-FSK frame whose
decoded content is known: it must match the 2-FSK decode of the source frame.

Symbol mapping (level index 0 = lowest frequency), matching the Gray decode in
dfe_compute() (dec ^= dec >> 1):
    dibit 00 -> -3A, 01 -> -A, 11 -> +A, 10 -> +3A

The dibit mapping and the phase A/B bit order follow libflex's own conventions
(dfe_compute() and get_flex_word()); they have not been checked against a 4-FSK
transmission from a real transmitter. The preamble models only the end of Sync 2
(alternation, then C-bar); the BS2, C, and inverted BS2 fields are omitted.

Stream layout:
    [preamble: alternating +3A/-3A] [C-bar 0x127B: 8 symbols] [2816 data symbols]
    [optional trailing symbols] [optional single extra byte]
Every sample is ideal_level + DC + Gaussian noise. Generation fails if any symbol would
be misclassified at the ideal thresholds (DC - 2A, DC, DC + 2A).

Sample format matches the AX5043 raw soft bits: one sample per symbol, big-endian
int16, soft value stored << 2. Decode a sample with
((int16_t)(hi << 8 | lo)) >> 2.

Usage (from the libflex root):
    # Default vectors (test/data/fsk4_3200_synthetic.{c,h})
    tools/gen_fsk4_synthetic.py test/data/fsk2_3200.c test/data

    # One custom stream
    tools/gen_fsk4_synthetic.py test/data/fsk2_3200.c OUTDIR --name my_stream \\
        --amplitude 350 --dc -120 --sigma 40 --seed 7 --lead-in 0 --trailing 32

    # A set of streams described by a JSON spec (see tools/fsk4_variants.json)
    tools/gen_fsk4_synthetic.py test/data/fsk2_3200.c OUTDIR --variants tools/fsk4_variants.json
"""

import argparse
import json
import random
import re
import sys

FRAME_BYTES = 704  # 11 blocks * 64 bytes at 3200 bps
DATA_SYMBOLS = FRAME_BYTES * 4
SYNC_C_BAR = 0x127B  # ~0xED84, sent as 8 four-level symbols (2 bits each, MSB first)
GRAY_TO_LEVEL = {0b00: 0, 0b01: 1, 0b11: 2, 0b10: 3}
LEVEL_TO_GRAY = {v: k for k, v in GRAY_TO_LEVEL.items()}
LEVEL_MULTIPLIER = [-3, -1, 1, 3]
INT16_MAX = 32767

# Defaults reproduce test/data/fsk4_3200_synthetic.{c,h}
DEFAULT_SOURCE = "fsk2_3200_alpha"
DEFAULT_AMPLITUDE = 200
DEFAULT_DC = 20
DEFAULT_SIGMA = 30.0
DEFAULT_SEED = 1600
DEFAULT_LEAD_IN = 40


def load_frame(path, array_name):
    src = open(path).read()
    m = re.search(re.escape(array_name) + r"\[[^\]]*\]\s*=\s*\{([^}]*)\}", src)
    if not m:
        sys.exit(f"error: array {array_name} not found in {path}")
    data = [int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", m.group(1))]
    offset = 1 if data[0] == 0x55 else 0  # leftover sync-B byte in some captures
    if data[offset : offset + 2] != [0x12, 0x7B]:
        sys.exit(f"error: {array_name} does not start with C-bar")
    frame = data[offset + 2 : offset + 2 + FRAME_BYTES]
    # C zero-fills an array's uninitialized tail, so pad short initializers the same way
    # (fsk2_3200_short_addr_phase_b initializes 705 of its 707 bytes).
    if len(frame) < FRAME_BYTES - 8:
        sys.exit(f"error: {array_name} holds fewer than {FRAME_BYTES} frame bytes")
    frame += [0] * (FRAME_BYTES - len(frame))
    return frame


def frame_to_levels(frame):
    levels = []
    for byte in frame:
        for shift in (6, 4, 2, 0):
            levels.append(GRAY_TO_LEVEL[(byte >> shift) & 0x3])
    return levels


def c_bar_levels():
    return [GRAY_TO_LEVEL[(SYNC_C_BAR >> shift) & 0x3] for shift in range(14, -2, -2)]


def build_stream(frame, amplitude, dc, sigma, seed, lead_in, trailing, odd_byte, rng=None):
    """Returns (bytes, c_bar_start). rng may be passed to continue an existing sequence."""
    if amplitude <= 0:
        sys.exit("error: amplitude must be positive")
    if (3 * amplitude + abs(dc) + 6 * sigma) * 4 > INT16_MAX:
        sys.exit("error: amplitude/dc/sigma too large for the int16 << 2 sample format")
    rng = rng or random.Random(seed)

    levels = [3 if i % 2 == 0 else 0 for i in range(lead_in)]
    c_bar_start = len(levels)
    levels += c_bar_levels()
    levels += frame_to_levels(frame)
    trailing_rng = random.Random(seed ^ 0x5A5A)
    levels += [trailing_rng.randrange(4) for _ in range(trailing)]

    samples = []
    for lvl in levels:
        ideal = LEVEL_MULTIPLIER[lvl] * amplitude + dc
        s = int(round(ideal + rng.gauss(0.0, sigma))) if sigma > 0 else ideal
        samples.append(s)

    # Guarantee: no symbol errors at the ideal thresholds
    for i, (lvl, s) in enumerate(zip(levels, samples)):
        x = s - dc
        got = 0 if x < -2 * amplitude else 1 if x < 0 else 2 if x < 2 * amplitude else 3
        if got != lvl:
            sys.exit(f"error: noise caused a symbol error at sample {i}; change seed or sigma")

    out = []
    for s in samples:
        raw = (s << 2) & 0xFFFF
        out += [(raw >> 8) & 0xFF, raw & 0xFF]
    if odd_byte:
        out.append(rng.randrange(256))

    # Self-check: the data portion round-trips to the source frame
    rebuilt = []
    base = c_bar_start + 8
    for i in range(FRAME_BYTES):
        byte = 0
        for lvl in levels[base + 4 * i : base + 4 * i + 4]:
            byte = (byte << 2) | LEVEL_TO_GRAY[lvl]
        rebuilt.append(byte)
    assert rebuilt == frame
    return out, c_bar_start


def c_array(name, size, data):
    lines = [f"const uint8_t {name}[{size}] = {{"]
    for i in range(0, len(data), 16):
        lines.append("\t" + ", ".join(f"0x{b:02x}" for b in data[i : i + 16]) + ",")
    lines.append("};")
    return "\n".join(lines)


def write_default(src_path, outdir):
    """Writes fsk4_3200_synthetic.{c,h}: an aligned (data-only) array and a with-sync array."""
    frame = load_frame(src_path, DEFAULT_SOURCE)
    rng = random.Random(DEFAULT_SEED)

    # Aligned: data portion only (no preamble, no C-bar)
    aligned = []
    for lvl in frame_to_levels(frame):
        s = int(round(LEVEL_MULTIPLIER[lvl] * DEFAULT_AMPLITUDE + DEFAULT_DC + rng.gauss(0.0, DEFAULT_SIGMA)))
        raw = (s << 2) & 0xFFFF
        aligned += [(raw >> 8) & 0xFF, raw & 0xFF]
    with_sync, c_bar_start = build_stream(frame, DEFAULT_AMPLITUDE, DEFAULT_DC, DEFAULT_SIGMA,
                                          DEFAULT_SEED, DEFAULT_LEAD_IN, 0, False, rng=rng)

    header = f"""#ifndef FSK4_3200_SYNTHETIC_H_
#define FSK4_3200_SYNTHETIC_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of {DEFAULT_SOURCE}: Alphanumeric page to A123455555
// One sample per symbol, big-endian int16, soft value stored << 2

/// Number of symbols in the data portion of a 3200 bps frame (11 blocks * 256 symbols)
#define FSK4_3200_DATA_SYMBOLS {DATA_SYMBOLS}

/// Data portion only: sample 0 is the first symbol of block 0.
#define FSK4_3200_SYNTHETIC_ALIGNED_SIZE {len(aligned)}
extern const uint8_t fsk4_3200_synthetic_aligned[FSK4_3200_SYNTHETIC_ALIGNED_SIZE];

/// {DEFAULT_LEAD_IN} alternating outer-level symbols, then C-bar (0x127B) as 8 four-level
/// symbols using the data's dibit mapping (-3,-1,-3,+3,-1,+1,+3,+1), then the data portion.
#define FSK4_3200_SYNTHETIC_C_BAR_START {c_bar_start}
#define FSK4_3200_SYNTHETIC_LEAD_IN_SYMBOLS {c_bar_start + 8}
#define FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE {len(with_sync)}
extern const uint8_t fsk4_3200_synthetic_with_sync[FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE];

#endif // FSK4_3200_SYNTHETIC_H_
"""
    body = (
        '#include "fsk4_3200_synthetic.h"\n\n'
        + c_array("fsk4_3200_synthetic_aligned", "FSK4_3200_SYNTHETIC_ALIGNED_SIZE", aligned)
        + "\n\n"
        + c_array("fsk4_3200_synthetic_with_sync", "FSK4_3200_SYNTHETIC_WITH_SYNC_SIZE", with_sync)
        + "\n"
    )
    open(f"{outdir}/fsk4_3200_synthetic.h", "w").write(header)
    open(f"{outdir}/fsk4_3200_synthetic.c", "w").write(body)
    print(f"fsk4_3200_synthetic: aligned {len(aligned)} bytes, with_sync {len(with_sync)} bytes")


def write_stream(src_path, outdir, v):
    """Writes fsk4_3200_<name>.{c,h} for one stream description (dict)."""
    name = v["name"]
    source = v.get("source", DEFAULT_SOURCE)
    frame = load_frame(src_path, source)
    data, c_bar_start = build_stream(
        frame,
        v["amplitude"],
        v["dc"],
        v["sigma"],
        v["seed"],
        v["lead_in"],
        v.get("trailing", 0),
        v.get("odd_byte", False),
    )
    ident = f"fsk4_3200_{name}"
    macro = ident.upper()
    params = (
        f"A={v['amplitude']} DC={v['dc']} sigma={v['sigma']} seed={v['seed']} "
        f"lead_in={v['lead_in']} trailing={v.get('trailing', 0)} odd_byte={v.get('odd_byte', False)}"
    )
    header = f"""#ifndef {macro}_H_
#define {macro}_H_

#include <stdint.h>

// Synthetic 4-FSK 3200 bps soft samples of {source}
// {params}
// One sample per symbol, big-endian int16, soft value stored << 2

#define {macro}_SIZE {len(data)}
#define {macro}_C_BAR_START {c_bar_start}
extern const uint8_t {ident}[{macro}_SIZE];

#endif // {macro}_H_
"""
    body = (
        f'#include "{ident}.h"\n\n'
        + c_array(ident, f"{macro}_SIZE", data)
        + "\n"
    )
    open(f"{outdir}/{ident}.h", "w").write(header)
    open(f"{outdir}/{ident}.c", "w").write(body)
    print(f"{ident}: {len(data)} bytes, C-bar at sample {c_bar_start} ({params})")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("source_file", help="path to test/data/fsk2_3200.c")
    p.add_argument("outdir")
    p.add_argument("--variants", help="JSON file: list of stream descriptions")
    p.add_argument("--name", help="generate one stream named fsk4_3200_<name>")
    p.add_argument("--source", default=DEFAULT_SOURCE, help="source frame array name")
    p.add_argument("--amplitude", type=int, default=DEFAULT_AMPLITUDE, help="inner level A")
    p.add_argument("--dc", type=int, default=DEFAULT_DC, help="DC offset D")
    p.add_argument("--sigma", type=float, default=DEFAULT_SIGMA, help="Gaussian noise sigma")
    p.add_argument("--seed", type=int, default=DEFAULT_SEED)
    p.add_argument("--lead-in", type=int, default=DEFAULT_LEAD_IN, help="preamble symbols")
    p.add_argument("--trailing", type=int, default=0, help="random symbols after the frame")
    p.add_argument("--odd-byte", action="store_true", help="append one extra byte")
    args = p.parse_args()

    if args.variants:
        for v in json.load(open(args.variants)):
            write_stream(args.source_file, args.outdir, v)
    elif args.name:
        write_stream(args.source_file, args.outdir, {
            "name": args.name, "source": args.source, "amplitude": args.amplitude,
            "dc": args.dc, "sigma": args.sigma, "seed": args.seed, "lead_in": args.lead_in,
            "trailing": args.trailing, "odd_byte": args.odd_byte,
        })
    else:
        write_default(args.source_file, args.outdir)


if __name__ == "__main__":
    main()
