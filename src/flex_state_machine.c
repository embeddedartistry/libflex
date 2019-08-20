#include <assert.h>
#include "flex_state_machine.h"
#include "flex_decoder.h"
#include "flex_defs.h"
#include "am_util.h"

#define DEBUG
#ifdef DEBUG
#define debug_printf am_util_debug_printf
#else
#define debug_printf(...)
#endif

/// Uncomment to see when RESYNC messages are received
//#define DEBUG_RESYNC

/*************
* Prototypes *
*************/

static flex_state_t initial_rx_handler(flex_payload_t* flex_payload,const uint8_t* payload, size_t len);
static flex_state_t rx_2fsk_handler(flex_payload_t* flex_payload,const uint8_t* payload, size_t len);
static flex_state_t rx_4fsk_handler(flex_payload_t* flex_payload,uint8_t* payload, size_t len);
static flex_state_t check_sync_a1(flex_payload_t* flex_payload,uint16_t value);

/***************
* Declarations *
***************/

static const uint16_t sync_a1_inverse[FLEX_MODE_MAX] =
{
    (uint16_t)~FLEX_SYNC_A11,
    (uint16_t)~FLEX_SYNC_A12,
    (uint16_t)~FLEX_SYNC_A13,
    (uint16_t)~FLEX_SYNC_A14,
    (uint16_t)~FLEX_SYNC_ARESYNC,
};

/***********************
* Initial RX Functions *
***********************/

flex_state_t initial_rx_handler(flex_payload_t* flex_payload, const uint8_t* payload, size_t len)
{
    flex_state_t next_state = FLEX_STATE_WAIT_FOR_RX;

    // Reset flex frame state
    flex_payload->frame_valid = false;

    if(len != 8)
    {
        debug_printf("Invalid packet length, returning to WAIT_FOR_RX state: %d\n", len);
    }
    else
    {
        uint16_t* sync_a2_hdr = (uint16_t*)&payload[2];
        uint16_t sync_a2_hdr_swapped = SWAP_ENDIAN_16(*sync_a2_hdr);
        if(sync_a2_hdr_swapped != (uint16_t)~FLEX_SYNC_A2)
        {
            debug_printf("Invalid sync A2 value: 0x%x, expected: 0x%x\n", sync_a2_hdr_swapped, (uint16_t)~FLEX_SYNC_A2);
            return FLEX_STATE_WAIT_FOR_RX;
        }

        uint16_t* sync_a1_hdr = (uint16_t*)payload;
        next_state = check_sync_a1(flex_payload, *sync_a1_hdr);

        if(next_state != FLEX_STATE_WAIT_FOR_RX)
        {
            next_state = process_fiw(SWAP_ENDIAN_32(*(uint32_t*)(&payload[4])),
                &flex_payload->frame, next_state);
        }
    }

    return next_state;
}

flex_state_t check_sync_a1(flex_payload_t* flex_payload, uint16_t value)
{
    flex_state_t next_state = FLEX_STATE_WAIT_FOR_RX;
    flex_mode_t mode;

    uint16_t value_swapped = SWAP_ENDIAN_16(value);

    for(mode = FLEX_MODE_2FSK_1600BPS; mode < FLEX_MODE_MAX; mode++)
    {
        if((uint16_t)value_swapped == sync_a1_inverse[mode])
        {
            break;
        }
    }

    switch(mode)
    {
        case FLEX_MODE_2FSK_1600BPS:
            debug_printf("Mode identified: 2FSK, 1600bps\n");
            flex_payload->mode = FLEX_MODE_2FSK_1600BPS;
            next_state = FLEX_STATE_2FSK_PREPARE_RX_AT_1600_BPS;
            break;
        case FLEX_MODE_2FSK_3200BPS:
            debug_printf("Mode identified: 2FSK, 3200bps\n");
            flex_payload->mode = FLEX_MODE_2FSK_3200BPS;
            next_state = FLEX_STATE_2FSK_PREPARE_RX_AT_3200_BPS;
            break;
        case FLEX_MODE_4FSK_3200BPS:
            debug_printf("Mode identified: 4FSK, 3200bps\n");
            flex_payload->mode = FLEX_MODE_4FSK_3200BPS;
            next_state = FLEX_STATE_4FSK_PREPARE_RX_3200_BPS;
            break;
        case FLEX_MODE_4FSK_6400BPS:
            debug_printf("Mode identified: 4FSK, 6400bps\n");
            flex_payload->mode = FLEX_MODE_4FSK_6400BPS;
            next_state = FLEX_STATE_4FSK_PREPARE_RX_6400_BPS;
            break;
        case FLEX_MODE_RESYNC:
#ifdef DEBUG_RESYNC
            debug_printf("Resync message - returning to RX\n");
#endif
            next_state = FLEX_STATE_WAIT_FOR_RX;
            break;
        case FLEX_MODE_MAX:
        default:
            debug_printf("No valid sync match found for 0x%x\n", value_swapped);
            next_state = FLEX_STATE_WAIT_FOR_RX;
    };

    return next_state;
}

/******************
* 2FSK  Functions *
******************/

flex_state_t rx_2fsk_handler(flex_payload_t* flex_payload, const uint8_t* payload, size_t len)
{
    uint8_t offset = 0;

    if(payload[0] == 0x55)
    {
        // With the radio configuration for 3200bps 2-FSK, we end up receiving
        // an extra 8 bits of the B sync field. So if payload[0] is 0x55, we're
        // going to strip it off via an offset.
        offset = 1;
        len -= offset;
    }

    debug_printf("Interpreting 2-FSK Message (len: %d)\n", len);

    // First thing: check that C-bar is correct and in the first two bytes, or we've failed to RX
    const uint16_t* sync_c_hdr = (const uint16_t*)(&payload[offset]);
    uint16_t sync_c_hdr_swapped = SWAP_ENDIAN_16(*sync_c_hdr);
    if(sync_c_hdr_swapped != (uint16_t)~FLEX_SYNC_C)
    {
        debug_printf("Invalid sync C value: 0x%x, expected: 0x%x\n", sync_c_hdr_swapped, (uint16_t)~FLEX_SYNC_C);
        return FLEX_STATE_PREPARE_FOR_RX;
    }

    offset += sizeof(uint16_t); // bypass C-bar
    len -= offset; // exclude C-bar

    convert_to_blocks(&payload[offset], len, flex_payload->mode, &flex_payload->frame);
    validate_blocks(&flex_payload->frame);

    // Next, process the block information word
    uint32_t biw_raw = *(const uint32_t*)(&(flex_payload->frame.blocks[0].word[0]));
    bool result = process_biw(biw_raw, &flex_payload->frame);
    if(!result)
    {
        debug_printf("Error processing BIW. Returning to wait state\n");
        return FLEX_STATE_PREPARE_FOR_RX;
    }

    parse_for_additional_biws(&flex_payload->frame);

    find_all_non_instruction_vectors(&flex_payload->frame);
    //TODO: find_all_instruction_vectors(&frame);

    // Back to RX!
    return FLEX_STATE_PREPARE_FOR_RX;
}

/******************
* 4FSK  Functions *
******************/

flex_state_t rx_4fsk_sync_handler(flex_payload_t* flex_payload, uint8_t* payload, size_t len, flex_state_t curr_state)
{
    int16_t sync_decoded[20];
    size_t working_len = (len > (20 * sizeof(int16_t))) ? (20 * sizeof(int16_t)) : len;

    condition_data_4fsk(payload, working_len, (uint8_t*)&sync_decoded[0]);
    unsigned best_index = sync_4fsk_find_peak((const uint8_t*)sync_decoded, working_len);
    debug_printf("Peak index: %d\n", best_index);

    csi_compute(flex_payload->dfe.csi, &sync_decoded[best_index]);
    dfe_compute_coeff(&flex_payload->dfe);
    best_index += 7; // why?

    flex_payload->dfe.sample = sync_decoded[best_index];
    best_index++;

    flex_payload->dfe.shift_reg = (uint8_t) ~((FLEX_SYNC_C) >> 2); // TODO: Why?
    dfe_compute(&flex_payload->dfe, sync_decoded[best_index] - flex_payload->dfe.csi[3]);
    best_index++;
    flex_payload->dfe.count = 0;

    // Run on remainder of values from best_index (already advanced above) to len (even count only)...
    uint8_t starting_index = ((best_index) * 2);
    uint8_t remaining_length = len - starting_index;

    debug_printf("Calculating shift_reg for remaining values after best_index. Remaining len: %d\n", remaining_length);
    // Start at payload[1], because payload[0] will store the length of samples here
    len = handle_4fsk_rx(flex_payload, &payload[1], len,
        &payload[starting_index], remaining_length);

    payload[0] = len;

    return curr_state == FLEX_STATE_4FSK_SYNC_3200BPS ? FLEX_STATE_4FSK_SYNCED_3200BPS : FLEX_STATE_4FSK_SYNCED_6400BPS;
}

flex_state_t rx_4fsk_handler(flex_payload_t* flex_payload, uint8_t* payload, size_t len)
{
    uint8_t offset = 0;
    debug_printf("Interpreting 4-FSK Message (len %d)\n", len);

    // TODO: commonize with 2FSK decoding

    convert_to_blocks(&payload[offset], len - offset, flex_payload->mode, &flex_payload->frame);
    validate_blocks(&flex_payload->frame);

    // Next, process the block information word
    uint32_t biw_raw = *(const uint32_t*)(&(flex_payload->frame.blocks[0].word[0]));
    bool result = process_biw(biw_raw, &flex_payload->frame);
    if(!result)
    {
        debug_printf("Error processing BIW. Returning to wait state\n");
        return FLEX_STATE_PREPARE_FOR_RX;
    }

    parse_for_additional_biws(&flex_payload->frame);

    find_all_non_instruction_vectors(&flex_payload->frame);

    // Back to RX!
    return FLEX_STATE_PREPARE_FOR_RX;
}

size_t handle_4fsk_rx(flex_payload_t* flex_payload, uint8_t* buffer, size_t remaining_capacity,
                      uint8_t* rx_payload, size_t len)
{
    // This requires even numbers
    assert(!(len & 1));

    // Condition bytes in payload
    condition_data_4fsk(rx_payload, len, rx_payload);

    // Converted values represent the input types but as an int16_t instead of uint8_t.
    int16_t* rx_payload_converted = (int16_t*) rx_payload;
    size_t len_converted = len >> 1;
    size_t added_count = 0;

    for(unsigned i = 0; i < len_converted; i++)
    {
        int16_t value = rx_payload_converted[i];
        value -= flex_payload->dfe.csi[3];
        dfe_compute(&flex_payload->dfe, value);
        if(flex_payload->dfe.count & 0xFC)
        {
            buffer[added_count] = (uint8_t)flex_payload->dfe.shift_reg;
            flex_payload->dfe.count = 0;
            added_count++;

            if(added_count == remaining_capacity)
            {
                break;
            }
        }
    }

    return added_count;
}

/*******************
* State Entry Func *
*******************/

flex_state_t interpret_message(const flex_state_t curr_state, flex_payload_t* flex_payload,
                               uint8_t* payload, size_t len)
{
    flex_state_t next_state = FLEX_STATE_WAIT_FOR_RX;

    switch(curr_state)
    {
        case FLEX_STATE_WAIT_FOR_RX:
            next_state = initial_rx_handler(flex_payload, payload, len);
            break;
        case FLEX_STATE_2FSK_RX:
            next_state = rx_2fsk_handler(flex_payload, payload, len);
            break;
        case FLEX_STATE_4FSK_SYNC_3200BPS:
        case FLEX_STATE_4FSK_SYNC_6400BPS:
            next_state = rx_4fsk_sync_handler(flex_payload, payload, len, curr_state);
            break;
        case FLEX_STATE_4FSK_RX:
            next_state = rx_4fsk_handler(flex_payload, payload, len);
            break;
        case FLEX_STATE_MAX:
        default:
            assert(0 && "Invalid state");
    };

    return next_state;
}

void flex_decoder_register_timestamp_function(timestamp_func_t func)
{
    register_timestamp_function(func);
}

void flex_decoder_register_enqueue_func(enqueue_func_t func)
{
    register_enqueue_func(func);
}

void flex_decoder_register_addr_filter_func(addr_filter_func_t func)
{
    register_addr_filter_func(func);
}
