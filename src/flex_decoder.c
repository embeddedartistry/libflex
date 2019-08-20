#include <assert.h>
#include "flex_decoder.h"
#include "flex_defs.h"
#include "am_util.h"

/**************
* Definitions *
**************/

#define DEBUG
#ifdef DEBUG
#define debug_printf am_util_debug_printf
#else
#define debug_printf(...)
#endif

// Debug BIW decoding
#define DEBUG_BIW

// Debug FIW decoding
#define DEBUG_FIW

// Debug BCH validation, checksum validation, error correction
//#define DEBUG_VALIDATION_CHECKS

// Debug decoding statements
#define DEBUG_DECODING

// Debug address decoding statements
#define DEBUG_ADDRESS

// TODO: handle carry on case? (carry on = 1 - traffic overflow into next frame)

static const unsigned char BitReverseTable256[256] =
{
#   define R2(n)     n,     n + 2*64,     n + 1*64,     n + 3*64
#   define R4(n) R2(n), R2(n + 2*16), R2(n + 1*16), R2(n + 3*16)
#   define R6(n) R4(n), R4(n + 2*4 ), R4(n + 1*4 ), R4(n + 3*4 )
    R6(0), R6(2), R6(1), R6(3)
};

typedef enum {
    TASK_VALIDATE_CHECKSUM = (1 << 0),
    TASK_REPAIR_1 = (1 << 1),
    TASK_REPAIR_2 = (1 << 2),
} flex_val_task_t;

typedef enum {
    VALIDATE_FAIL = 0,
    VALIDATE_PASS,
    VALIDATE_REPAIRED_1,
    VALIDATE_REPAIRED_2,
} flex_val_result_t;

#define MAX_MSG_BUF_LEN 128

typedef struct {
    uint32_t addr;
    uint16_t length;
    flex_supported_format_e format;
    uint32_t timestamp;
    uint8_t buffer[MAX_MSG_BUF_LEN];
} flex_parsed_msg_t;

/*************
* Prototypes *
*************/

static int flex_invc_correlator(const int16_t* p);
static uint32_t* getWord(flex_frame_t* frame, unsigned word);
static bool validateBCH(uint32_t input);
static bool validateMotorolaChecksum(uint32_t word);
static flex_val_result_t attempt_repair(uint32_t* word, flex_val_task_t task);
static flex_val_result_t attempt_repair_nonBCH(uint32_t* word, flex_val_task_t task);
static flex_val_result_t validateWord(uint32_t* word, flex_val_task_t task);
static flex_val_result_t validateNonBCHWord(uint32_t* word, flex_val_task_t);
static uint32_t recreate_crc(uint32_t input);
static void process_biw_extra(uint32_t biw_raw);
static void decode_alpha_msg(flex_frame_t* frame, flex_alpha_msg_header_t* hdr,
                             uint8_t start, uint8_t length, flex_parsed_msg_t* msg);
static uint8_t getWordValidity(flex_frame_t* frame, uint8_t word);
static flex_vector_t decodeVector(flex_frame_t* frame, uint32_t vector_start, uint32_t address);
static uint32_t decodeAddress(flex_frame_t* frame, uint8_t address_start);
static bool checkForLongAddress(flex_frame_t* frame, uint8_t addr_pos);
static bool isAddressLong(uint32_t address_decoded);
static void validate_single_block(flex_block_t* block);
static uint32_t get_flex_word(const uint8_t* payload, uint8_t word_position, flex_mode_t mode);
static uint32_t shortBinaryToCapcode(uint32_t address);
static uint32_t longBinaryToCapcode(uint32_t addr1, uint32_t addr2);
static void enqueue_message(flex_parsed_msg_t* msg);

/***************
* Declarations *
***************/

static timestamp_func_t get_timestamp_ = NULL;
static enqueue_func_t enqueue_msg_ = NULL;
static addr_filter_func_t filter_func_ = NULL;

/**********
* Helpers *
**********/

void enqueue_message(flex_parsed_msg_t* msg)
{
    debug_printf("[To: %d] [@: %d] (fmt: %d) (len: %d)\n",
            msg->addr, msg->timestamp, msg->format, msg->length);
    if(msg->format == FLEX_FORMAT_ALPHANUMERIC)
    {
        debug_printf("Message: %s\n", msg->buffer);
    }

    if(enqueue_msg_)
    {
        bool result = enqueue_msg_(msg->addr, msg->timestamp, msg->format, msg->length, msg->buffer);
        assert(result == true); // else: failed to enqueue, we need to debug.
    }
    else
    {
        debug_printf("No enqueue function is registered, dropping message\n");
    }
}

bool isAddressLong(uint32_t address_decoded)
{
    return (address_decoded >= FLEX_LONG_ADDRESS_CAPCODE_MIN);
}

uint32_t shortBinaryToCapcode(uint32_t address)
{
    return address - SHORT_CAPCODE_CONVERSION;
}

uint32_t longBinaryToCapcode(uint32_t addr1, uint32_t addr2)
{
    uint16_t addr2_complement = (uint16_t)~addr2;
    return ((addr2_complement * SHORT_CAPCODE_CONVERSION) + LONG_CAPCODE_CONVERSION + addr1);
}

uint32_t* getWord(flex_frame_t* frame, unsigned word)
{
    // TODO: verify:
    //return (uint32_t*)(&frame->blocks[word>>3].word[word & ((1U << 8) - 1)]);
    return &(frame->blocks[word/8].word[word%8]);
}

flex_val_result_t attempt_repair_nonBCH(uint32_t* word, flex_val_task_t task)
{
    flex_val_result_t result = VALIDATE_FAIL;
    uint8_t counter;
    uint8_t counter2;
    uint32_t value = *word;

    /**
    * We're differing here from the BCH-based approach because we want to assume
    * first that the checksum is correct... we can start modifying the checksum first,
    * but then we tend to make things "repaired" but wrong by changing the checksum and
    * not the data...
    */

    if(task & TASK_REPAIR_1)
    {
        for(counter = 32; counter > 0; counter--)
        {
            if(validateMotorolaChecksum(value^(1 << (counter - 1))))
            {
                value = (value^(1 << (counter - 1)));
                *word = value;
#ifdef DEBUG_VALIDATION_CHECKS
                debug_printf("Repaired value with 1 bit error, now: 0x%x\n", value);
#endif
                return VALIDATE_REPAIRED_1;
            }
        }
    }

    if(task & TASK_REPAIR_2)
    {
        for(counter2 = 32; counter2 > 0; counter2--)
        {
            for(counter = counter2 - 1; counter > 0; counter--)
            {
                if(validateMotorolaChecksum((value^(1 << (counter - 1)))^(1 << (counter2 - 1))))
                {
                    value = (value^(1 << (counter - 1)))^(1 << (counter2 - 1));
                    *word = value;
#ifdef DEBUG_VALIDATION_CHECKS
                    debug_printf("Repaired value with 2 bit error, now: 0x%x\n", value);
#endif
                    return VALIDATE_REPAIRED_2;
                }
            }
        }
    }

    return result;
}

flex_val_result_t attempt_repair(uint32_t* word, flex_val_task_t task)
{
    flex_val_result_t result = VALIDATE_FAIL;
    uint8_t counter;
    uint8_t counter2;
    uint32_t value = *word;

    if(task & TASK_REPAIR_1)
    {
        for(counter = 0; counter < 31; counter++)
        {
            if(validateBCH(value^(1 << counter)))
            {
                value = (value^(1<<counter));
                *word = value;
                if((task & TASK_VALIDATE_CHECKSUM))
                {
                    return validateMotorolaChecksum(value) ? VALIDATE_REPAIRED_1 : VALIDATE_FAIL;
                }
                else
                {
                    return VALIDATE_REPAIRED_1;
                }
            }
        }
    }

    if(task & TASK_REPAIR_2)
    {
        for(counter2 = 0; counter2 < 31; counter2++)
        {
            for(counter = counter2 + 1; counter < 31; counter++)
            {
                if(validateBCH((value^(1<<counter))^(1<<counter2)))
                {
#ifdef DEBUG_VALIDATION_CHECKS
                    debug_printf("BCH validated after correction\n");
#endif
                    value = (value^(1<<counter))^(1<<counter2);
                    *word = value;
                    if((task & TASK_VALIDATE_CHECKSUM))
                    {
#ifdef DEBUG_VALIDATION_CHECKS
                        debug_printf("Validating checksum after repair\n");
#endif
                        return validateMotorolaChecksum(value) ? VALIDATE_REPAIRED_2 : VALIDATE_FAIL;
                    }
                    else
                    {
                        return VALIDATE_REPAIRED_2;
                    }
                }
            }
        }
    }

    return result;
}

flex_val_result_t validateNonBCHWord(uint32_t* word, flex_val_task_t task)
{
    flex_val_result_t result = VALIDATE_PASS;
    uint32_t value = *word;

    if(*word == 0xAAAAAAAA)
    {
        // We can't actually repair Idle words :)
#ifdef DEBUG_VALIDATION_CHECKS
        debug_printf("Idle word detected: aborting validation\n");
#endif
        return VALIDATE_PASS;
    }

    if(!validateMotorolaChecksum(value))
    {
#ifdef DEBUG_VALIDATION_CHECKS
        debug_printf("Motorola checksum Invalid for word 0x%x, attempting repair\n", value);
#endif
        result = attempt_repair_nonBCH(word, task);
    }

    return result;
}

flex_val_result_t validateWord(uint32_t* word, flex_val_task_t task)
{
    flex_val_result_t result = VALIDATE_PASS;
    uint32_t value = *word;

    if(*word == 0xAAAAAAAA)
    {
        // We can't actually repair Idle words :)
#ifdef DEBUG_VALIDATION_CHECKS
        debug_printf("Idle word detected: aborting validation\n");
#endif
        return VALIDATE_PASS;
    }

    if(validateBCH(value))
    {
        // If we need to validate the checksum, the second argument will run
        // and if it is false (checksum failed), then we will change the result to fail.
        if((task & TASK_VALIDATE_CHECKSUM) && !validateMotorolaChecksum(value))
        {
            result = VALIDATE_FAIL;
        }
    }
    else
    {
#ifdef DEBUG_VALIDATION_CHECKS
        debug_printf("BCH Invalid for word 0x%x, attempting repair\n", value);
#endif
        result = attempt_repair(word, task);
    }

    return result;
}

uint32_t recreate_crc(uint32_t input)
{
    uint32_t codeword = input;
    uint32_t local_codeword = input; // BCH
    uint32_t parity = 0;

    for(int bit = 1; bit <= 21; bit++, codeword <<= 1)
    {
        if(codeword & 0x80000000)
        {
            codeword ^= 0xED200000;
        }
    }

    local_codeword |= (codeword >> 21);

    // calculate parity
    codeword = local_codeword;
    for(int bit = 1; bit <= 32; bit++, codeword <<= 1)
    {
        if(codeword & 0x80000000)
        {
            parity++;
        }
    }

    // make even parity
    if(parity & 1)
    {
        local_codeword++;
    }

    return local_codeword;
}

bool validateBCH(uint32_t input)
{
    uint32_t test_word = input & 0xFFFFF800; // Select only first 21 bits - other 10 are CRC + Parity
    return input == recreate_crc(test_word);
}

// Motorola checksum is the 4-bit checksum used by FIW and BIW
bool validateMotorolaChecksum(uint32_t word)
{
    uint8_t checksum;
    uint8_t totalizer = 0;

    checksum=((uint8_t)(word>>28))&0x0F;
    word>>=4;
    totalizer = REVERSE_BITS_8((uint8_t)word)&0x01;
    word>>=4;
    totalizer+= REVERSE_BITS_8((uint8_t)word)&0x0F;
    word>>=4;
    totalizer+= REVERSE_BITS_8((uint8_t)word)&0x0F;
    word>>=4;
    totalizer+= REVERSE_BITS_8((uint8_t)word)&0x0F;
    word>>=4;
    totalizer+= REVERSE_BITS_8((uint8_t)word)&0x0F;
    totalizer&=0x0F;
    totalizer = REVERSE_BITS_8(totalizer);
    totalizer^=0xFF;
    totalizer>>=4;

    return (totalizer == checksum);
}

void process_biw_extra(uint32_t biw_raw)
{
    uint32_t type = (biw_raw) >> 20;
    type = REVERSE_BITS_8((uint8_t)type) & 0x7;
    uint8_t month, day, seconds, minutes, hour;
    uint16_t year;

    switch(type)
    {
        // local id
        case 0x0:
            biw_raw >>= 17;
            debug_printf("LOCAL ID SET: TIMEZONE=0x%x\n", REVERSE_BITS_8((uint8_t)biw_raw) & 0x1F);
            debug_printf("WARNING: TIME NOT BEING HANDLED!\n");
            break;
        // MDY
        case 0x1:
            biw_raw >>= 7;
            month = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x0F;
            biw_raw >>= 5;
            day = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x1F;
            biw_raw >>= 5;
            year = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x1F;
            debug_printf("DATE SET: MONTH=%d, DAY=%d, YEAR=%d\n", month, day, year);
            debug_printf("WARNING: TIME NOT BEING HANDLED!\n");
            break;
        // HMS
        case 0x2:
            biw_raw >>= 6;
            seconds = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x07;
            seconds = (seconds * 7) + (seconds >> 1);
            biw_raw >>= 6;
            minutes = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x3F;
            biw_raw >>= 5;
            hour = REVERSE_BITS_8((uint8_t)(biw_raw)) & 0x1F;
            debug_printf("TIME SET: HOUR=%d, MIN=%d, SEC=%d\n", hour, minutes, seconds);
            debug_printf("WARNING: TIME NOT BEING HANDLED!\n");
        // Spare / offset
        case 0x3:
            debug_printf("SPARE/OFFSET SET\n");
            debug_printf("WARNING: THIS BIW IS IGNORED\n");
            break;
    }
}

uint32_t get_flex_word(const uint8_t* payload, uint8_t word_position, flex_mode_t mode)
{
    uint32_t word = 0;
    uint8_t bit_mask;
    uint8_t advancement;

    assert(word_position < 8);

    switch(mode)
    {
        case FLEX_MODE_2FSK_1600BPS:
            bit_mask = 0x80 >> word_position;
            advancement = 1;
            break;
        case FLEX_MODE_2FSK_3200BPS:
        case FLEX_MODE_4FSK_3200BPS:
            // 2 Blocks are interleaved so this math makes sense :)
            word_position = (word_position << 1) | ((word_position >> 3) & 1); // From AXSem Example
            if(word_position & 8)
            {
                payload++;
            }
            bit_mask = 0x80 >> (word_position & 7);
            advancement = 2;
            break;
        case FLEX_MODE_4FSK_6400BPS:
            // 4 Blocks are interleaved so this math makes sense :)
            word_position = (word_position << 2) | ((word_position >> 3) & 3); // From AXSem Example
            payload += ((word_position >> 3) & 3);
            bit_mask = 0x80 >> (word_position & 7);
            advancement = 4;
            break;
        default:
            assert(0); // Invalid mode
    };

    for(unsigned i = 0; i < 32; i++)
    {
        word <<= 1;
        if(*payload & bit_mask)
        {
            word |= 1;
        }
        payload += advancement;
    }

    return word;
}

void validate_single_block(flex_block_t* block)
{
    flex_val_result_t result;

    for(int i = 0; i < 8; i++)
    {
        result = validateWord(&block->word[i], TASK_REPAIR_2 /*| TASK_VALIDATE_CHECKSUM*/);
        if(result != VALIDATE_FAIL)
        {
            block->checksum |= (1 << i);
        }
#ifdef DEBUG_VALIDATION_CHECKS
        else
        {
            debug_printf("Could not recover error in word %d\n", i);
        }
#endif
    }
#if 0
    for(unsigned i = 0; i < 8; i++)
    {
        if(validateBCH(block->word[i]))
        {
            block->checksum |= (1 << i);
        }
        else
        {
            // Attempt to recover invalid blocks
            block->word[i] = recoverError(block->word[i]);
            if(validateBCH(block->word[i]))
            {
                debug_printf("Recovered error in word %d\n", i);
                block->checksum |= (1 << i);
            }
            else
            {
                debug_printf("Could not recover error in word %d\n", i);
            }
        }
    }
#endif
}

uint32_t reverse_bits_32(uint32_t input)
{
    uint32_t output;

    unsigned char* p = (unsigned char*)&input;
    unsigned char* q = (unsigned char*)&output;

    q[3] = BitReverseTable256[p[0]];
    q[2] = BitReverseTable256[p[1]];
    q[1] = BitReverseTable256[p[2]];
    q[0] = BitReverseTable256[p[3]];

    return output;
}

bool checkForLongAddress(flex_frame_t* frame, uint8_t addr_pos)
{
    bool result = false;

    uint32_t word1 = *getWord(frame, addr_pos);
    uint32_t word2 = *getWord(frame, addr_pos+1);

    if(((word1 & FLEX_LONG_ADDRESS_CHECK_FIELD) == 0) &&
        ((word2 & FLEX_LONG_ADDRESS_CHECK_FIELD) == FLEX_LONG_ADDRESS_CHECK_FIELD))
    {
        result = true;
    }

    return result;
}

uint32_t decodeAddress(flex_frame_t* frame, uint8_t addr_pos)
{
    // Make sure we try to repair the address words before using them
    // TODO: addr_pos never seems to match checksum, no matter what. And repairing it
    // does get us something good... but wrong. 1 but correction doesn't work, but we are
    // definitely 1 bit off in our current test message.
    //validateNonBCHWord(getWord(frame, addr_pos), TASK_REPAIR_1 | TASK_REPAIR_2);
    //validateNonBCHWord(getWord(frame, addr_pos+1), TASK_REPAIR_1 | TASK_REPAIR_2);

    bool long_address = checkForLongAddress(frame, addr_pos);
    uint32_t address = reverse_bits_32(*getWord(frame, addr_pos));
#ifdef DEBUG_ADDRESS
    debug_printf("Address raw word: 0x%x, reversed: 0x%x\n", *getWord(frame, addr_pos), address);
#endif
    address &= 0x1FFFFF; // Force 21 bits!

    if(long_address)
    {
        uint32_t address2 = reverse_bits_32(*getWord(frame, addr_pos + 1));
        address &= 0xFFFF; // Force 16 bits!
        address2 &= 0xFFFF; // Force 16 bits!
#ifdef DEBUG_ADDRESS
        debug_printf("Raw Address 0: 0x%x, Raw Address 1: 0x%x\n", address, address2);
#endif
        address = longBinaryToCapcode(address, address2);
#ifdef DEBUG_ADDRESS
        debug_printf("Decoded long address: %d\n", address);
#endif
    }
    else
    {
        address = shortBinaryToCapcode(address);
#ifdef DEBUG_ADDRESS
        debug_printf("Decoded short capcode: %d\n", address);
#endif
    }

    assert(address != 0); // 0 is an invalid flex address!

    return address;
}

// TODO: handle numeric, numeric short
flex_vector_t decodeVector(flex_frame_t* frame, uint32_t vector_start, uint32_t address)
{
    flex_vector_t vec;

    if(VALIDATE_FAIL == validateWord(getWord(frame, vector_start),
            TASK_VALIDATE_CHECKSUM | TASK_REPAIR_2))
    {
        debug_printf("Irreparable vector discarded: %d, value: 0x%x\n",
                vector_start, *getWord(frame, vector_start));
        vec.type=VECTOR_NULL;
    }
    else
    {
        uint32_t vword = *getWord(frame, vector_start);
        vec.type = REVERSE_BITS_8((uint8_t)(vword >> 20)) & 0x7;
        vec.address = address;
        switch(vec.type)
        {
            case VECTOR_ALPHA:
            case VECTOR_HEX:
            case VECTOR_SECURE:
                vword >>= 10;
                vec.length = REVERSE_BITS_8((uint8_t)vword) & 0x7F;
                vword >>= 7;
                vec.start = REVERSE_BITS_8((uint8_t)vword) & 0x7F;
#ifdef DEBUG_DECODING
                debug_printf("MESSAGE location word: %d, length: %d\n",
                    vec.start, vec.length);
#endif
                break;
            case VECTOR_NUMERIC:
#ifdef DEBUG_DECODING
                debug_printf("NUMERIC location word: %d, length: %d\n", vec.start, vec.length);
#endif
                break;
            case VECTOR_INSTRUCTION:
                vword >>= 7;
                vec.tempaddr = REVERSE_BITS_8((uint8_t)vword) & 0x0F;
                vword >>= 7;
                vec.tempframe = REVERSE_BITS_8((uint8_t)vword) & 0x7F;
#ifdef DEBUG_DECODING
                debug_printf("TEMPADDR INSTRUCTION: addr=0x%x, frame=%d\n",
                    vec.tempaddr, vec.tempframe);
#endif
                break;
        }
    }

    return vec;
}

uint8_t getWordValidity(flex_frame_t* frame, uint8_t word)
{
    // Check that the word we're using is valid
    // The second half is an alternative to (1 << (word % 8))
    return (frame->blocks[word/8].checksum) & (1 << (word % 8));
    // TODO: verify
    //return (frame->blocks[word >> 3].checksum) & (1 << (word & ((1U << 8) - 1)));
}

flex_alpha_msg_header_t decode_alpha_header(uint32_t first_word, uint32_t second_word)
{
    flex_alpha_msg_header_t hdr;

    hdr.word = first_word;
    hdr.fragmentcheck = REVERSE_BITS_8( (uint8_t)(first_word >> 24)); // Reverse k0..k7
    hdr.fragmentcheck |= (uint16_t)(REVERSE_BITS_8(
                        (uint8_t)(first_word >> 16)) & 0x03) << 8 ; // then k8..k9
    first_word >>= 4;
    hdr.maildrop = REVERSE_BITS_8((uint8_t)first_word) & 0x01;
    first_word >>= 1;
    hdr.retrieval = REVERSE_BITS_8((uint8_t)first_word) & 0x01;
    first_word >>= 6;
    hdr.messagenumber = REVERSE_BITS_8((uint8_t)first_word) & 0x3F;
    first_word >>= 2;
    hdr.fragmentnumber=REVERSE_BITS_8((uint8_t)first_word) & 0x03;
    first_word >>= 1;
    hdr.continued=REVERSE_BITS_8((uint8_t)first_word) & 0x01;

    // if this is the first fragment, decode the signature as well
    if(hdr.fragmentnumber == 3)
    {
        second_word>>=24;
        hdr.signature=REVERSE_BITS_8((uint8_t)second_word)&0x7F;
    }

    debug_printf("Alpha header: FRAGMENT=0x%x, FRAGMENT_CHECK=0x%x MSGNUM=%d, "
        "MAILDROP=%d, CONT=%d, SIG=0x%x\n",
        hdr.fragmentnumber, hdr.fragmentcheck, hdr.messagenumber, hdr.maildrop,
        hdr.continued, hdr.signature);

    return hdr;
}

void decode_alpha_msg(flex_frame_t* frame, flex_alpha_msg_header_t* hdr,
                      uint8_t start, uint8_t length, flex_parsed_msg_t* msg)
{
    // TODO: take in some kind of message struct and add to that?
    uint8_t word_count;
    uint8_t byte_count;

    assert(msg && hdr);

    msg->length = 0;
    msg->format = FLEX_FORMAT_ALPHANUMERIC;

     if(hdr->fragmentnumber == 0x03)
     {
        // TODO: in our final package to transmit over the network,
        // we need a bit to specify if it's an initial fragment or not
        // TODO: set message number
        // TODO: set length
        // TODO: set signature
        debug_printf("New message received.\n");
        // Offset by one byte for signature
        byte_count = 1;
     }
     else
     {
        // TODO: specify that it's not an initial fragment
        // TODO: set message number?
        // TODO: set length
        debug_printf("Message fragment received.\n");
        // No offset required - no signature
        byte_count = 0;
     }

     // read message words - each consisting of 3 bytes (except the first, potentially)
     for(word_count = start; word_count < (start + length); word_count++)
     {
        uint32_t w = *getWord(frame, word_count);
        uint8_t valid = getWordValidity(frame, word_count);
        if(!valid)
        {
            // TODO: how to actually handle? Why are we getting intermittent "bad" blocks?
            // TODO: is there something wrong with the way we are marking valid?
#if 0
Message content: C (0x43) D (0x44) E (0x45) F (0x46) G (0x47) H (0x48) [Invalid Fragment] I (0x49) J (0x4a) K (0x4b) [Invalid Fragment] L (0x4c) M (0x4d) N (0x4e) [Invalid Fragment] O (0x4f) P (0x50) Q (0x51) [Invalid Fragment] R (0x52) S (0x53) T (0x54) [Invalid Fragment] U (0x55) V (0x56) W (0x57) [Invalid Fragment] X (0x58) Y (0x59) Z (0x5a) [Invalid Fragment] 0 (0x30) 1 (0x31) 2 (0x32) [Invalid Fragment] 3 (0x33) 4 (0x34) 5 (0x35) [Invalid Fragment] 6 (0x36) 7 (0x37) 8 (0x38) [Invalid Fragment] 9 (0x39) [Invalid Fragment] U (0x55) * (0x2a) U (0x55)
#endif
        }
        for(; byte_count < 3; byte_count++)
        {
            char value = REVERSE_BITS_8((uint8_t)(w >> (24 - (7 * byte_count)))) & 0x7F;
            if(value > 0x1F)
            {
                msg->buffer[msg->length] = value;
                msg->length++;
            }
        }
        byte_count = 0;
     }

     if(msg->length < MAX_MSG_BUF_LEN)
     {
        msg->buffer[msg->length] = 0; // NULL terminate, at least for printing.
     }

     if(hdr->continued == 0)
     {
        debug_printf("Message completed.\n");
        msg->length++; // Include NULL in message
     }
     else
     {
        debug_printf("Message incomplete - expect more.\n");
        // Don't ++length because we don't want the NULL in the message
     }
}

/// Correlates an array of received samples with the inverted Sync C sequence (C-bar)
int flex_invc_correlator(const int16_t* p)
{
    int16_t acc = 0;
    int16_t x = *p++;

    acc -= x;
    x <<= 1;
    acc -= x;
    x = *p++;
    acc -= x;
    x = *p++;
    acc -= x;
    x <<= 1;
    acc -= x;
    x = *p++;
    acc += x;
    x <<= 1;
    acc += x;
    x = *p++;
    acc -= x;
    x = *p++;
    acc += x;
    x = *p++;
    acc += x;
    x <<= 1;
    acc += x;
    x = *p;
    acc += x;

    return acc;
}

/******************
* Implementations *
******************/

void register_timestamp_function(timestamp_func_t func)
{
    get_timestamp_ = func;
}

void register_enqueue_func(enqueue_func_t func)
{
    enqueue_msg_ = func;
}

void register_addr_filter_func(addr_filter_func_t func)
{
    filter_func_ = func;
}

void validate_blocks(flex_frame_t* frame)
{
    for(int i = 0; i < 11; i++)
    {
#ifdef DEBUG_VALIDATION_CHECKS
        debug_printf("Validating block %d\n", i);
#endif
        if(check_for_idle_block(frame, i) == false)
        {
            // IDLE blocks can't actually be validated - only validate non-IDLE
            validate_single_block(&(frame->blocks[i]));
        }
    }
}

// TODO: we need to support phase A, B, C, D. Right now we just grab phase A.
void convert_to_blocks(const uint8_t* payload, size_t len, flex_mode_t mode, flex_frame_t* frame)
{
    assert(len >= (11 * 8 * 4));
    unsigned bytes_per_block;

    switch(mode)
    {
        case FLEX_MODE_2FSK_1600BPS:
            debug_printf("Converting to blocks for 1600bps\n");
            bytes_per_block = BYTES_TO_ADVANCE_PER_BLOCK_1600BPS;
            break;
        case FLEX_MODE_2FSK_3200BPS:
        case FLEX_MODE_4FSK_3200BPS:
            debug_printf("Converting to blocks for 3200bps\n");
            bytes_per_block = BYTES_TO_ADVANCE_PER_BLOCK_3200BPS;
            break;
        case FLEX_MODE_4FSK_6400BPS:
            debug_printf("Converting to blocks for 6400bps\n");
            bytes_per_block = BYTES_TO_ADVANCE_PER_BLOCK_6400BPS;
            break;
    }

    for(int block_counter = 0; block_counter < 11; block_counter++)
    {
        for(int word_counter = 0; word_counter < 8; word_counter++)
        {
            frame->blocks[block_counter].word[word_counter] =
                get_flex_word(&(payload[block_counter * bytes_per_block]), word_counter, mode);
        }
    }
}

bool process_biw(uint32_t biw_raw, flex_frame_t* frame)
{
#ifdef DEBUG_BIW
    debug_printf("Raw BIW: 0x%x, reversed: 0x%x\n", biw_raw, reverse_bits_32(biw_raw));
#endif
    flex_val_result_t result = validateWord(&biw_raw, (TASK_VALIDATE_CHECKSUM | TASK_REPAIR_2));
    switch(result)
    {
        case VALIDATE_REPAIRED_1:
#ifdef DEBUG_BIW
            debug_printf("Recovered BIW with 1 bit error\n");
#endif
            break;
        case VALIDATE_REPAIRED_2:
#ifdef DEBUG_BIW
            debug_printf("Recovered BIW With 2 bits error\n");
#endif
            break;
        case VALIDATE_FAIL:

            debug_printf("Unable to validate/repair BIW for flex frame. Discarding frame.\n");
            return false;
            break;
    }

    biw_raw >>= 6;
    frame->biw.sys_frame_collapse = REVERSE_BITS_8((uint8_t)biw_raw) & 0x07;
    biw_raw>>=2;
    frame->biw.carry_on = REVERSE_BITS_8((uint8_t)biw_raw) & 0x03;
    biw_raw>>=6;
    frame->biw.vector_start = REVERSE_BITS_8((uint8_t)biw_raw) & 0x3F;
    biw_raw>>=2;
    frame->biw.eob_info = REVERSE_BITS_8((uint8_t)biw_raw) & 0x03;
    frame->biw.address_start = frame->biw.eob_info+1;
    biw_raw>>=4;
    frame->biw.priority = REVERSE_BITS_8((uint8_t)biw_raw)&0x0F;

#ifdef DEBUG_BIW
    debug_printf("Decoded BIW: Priority=%d, CarryOn=%d, VectorStart=%d, AddressStart=%d, "
                 "EOB=%d, Collapse=%d\n", frame->biw.priority, frame->biw.carry_on,
                 frame->biw.vector_start, frame->biw.address_start, frame->biw.eob_info,
                 frame->biw.sys_frame_collapse);
#endif

    return true;
}

// TODO: handle numeric, numeric short
void find_all_non_instruction_vectors(flex_frame_t* frame)
{
    unsigned vector_start = frame->biw.vector_start;
    unsigned address_start = frame->biw.address_start;
    int vec_count = (vector_start - frame->biw.eob_info) - 1;
    flex_alpha_msg_header_t hdr;
    static flex_parsed_msg_t msg; // TODO: find a better solution

    assert(vec_count > 0);

    for(int counter = 0; counter < vec_count; counter++)
    {
        flex_vector_t vec = decodeVector(frame, counter + vector_start,
            decodeAddress(frame, counter + address_start));

        if(isAddressLong(vec.address))
        {
            // Long addresses produce double vectors - so we need to skip the next vector
            // because the next vector stores the first word of the message, and then we
            // need to reduce message length by one to account for this (we're going to process
            // the correct length still)
            counter++;
            vec.length--;
        }

        if(filter_func_ && !filter_func_(vec.address))
        {
            debug_printf("Skipping non-whitelisted address: %d\n", vec.address);
            continue;
        }

        msg.addr = vec.address;

        if(get_timestamp_)
        {
            msg.timestamp = get_timestamp_();
        }
        else
        {
            msg.timestamp = 0;
        }

        switch(vec.type)
        {
            case VECTOR_ALPHA:
                // *getWord(frame, counter + vector_start) = 0;
                // TODO: do we need to clear the vector like above? If so, dont' forget that
                // we ++'d counter above, so you need to -1 in long addr mode
                if(isAddressLong(vec.address))
                {
                    // counter has already been adjusted, no need to +1 because of long address
                    validateWord(getWord(frame, counter + vector_start), TASK_REPAIR_2);
                    hdr = decode_alpha_header(*getWord(frame, counter + vector_start),
                                              *getWord(frame, vec.start));
                }
                else
                {
                    hdr = decode_alpha_header(*getWord(frame, vec.start),
                                              *getWord(frame, vec.start + 1));
                }

                 // Save message
                 validateWord(getWord(frame, vec.start), TASK_REPAIR_2);
                 decode_alpha_msg(frame, &hdr, vec.start, vec.length, &msg);
                 enqueue_message(&msg);
                break;
            // TODO: others!!!!
        }
    }
}

bool check_for_idle_block(flex_frame_t* frame, uint8_t block)
{
    bool result = false;

    if((frame->blocks[block].word[0] == 0xAAAAAAAA) &&
        (frame->blocks[block].word[1] == 0xAAAAAAAA))
    {
#ifdef DEBUG_VALIDATION_CHECKS
        debug_printf("Block %d is an IDLE block\n", block);
#endif
        result = true;
    }

    return result;
}

/// Conditions the samples read from the AX5043 FIFO
/// Swaps bytes, scales the sample to avoid data path overflows in the following computations
void condition_data_4fsk(uint8_t* payload, size_t len, uint8_t* decoded)
{
    unsigned counter = 0;
    unsigned adjusted_length = len >> 1;

    assert(!(len & 1)); // Only even inputs!

    do
    {
        int16_t x = payload[counter];
        x <<= 8;
        x |= payload[counter + 1];
        x >>= 2;
        *((int16_t* )(&decoded[counter])) = x;
        counter += 2;
    } while(--adjusted_length);
}

/// Finds the exact symbol timing by searching for the best correlation with the inverted
/// Sync C sequence
unsigned sync_4fsk_find_peak(const uint8_t* payload, size_t len)
{
    unsigned best_index = 0;
    int best_corr = 0;

    for(int i = 0; i < 8; i++)
    {
        int corr = flex_invc_correlator((int16_t*)(&payload[i*2]));
        //debug_printf("Calculated corr: %d, index: %d\n", corr, i * 2);
        if(corr > best_corr)
        {
            best_corr = corr;
            best_index = i;
        }
    }

    return best_index; // TODO: check this in the math later - should we return best_index * 2 to make things easier?
}

flex_state_t process_fiw(uint32_t fiw_raw, flex_frame_t* frame, flex_state_t next_state)
{
    // Make sure this is valid BCH
    bool valid_bch = validateBCH(fiw_raw);
    if(!valid_bch)
    {
        debug_printf("FIW error: invalid BCH, returning to wait state\n");
        return FLEX_STATE_WAIT_FOR_RX;
    }

    // Check the Motorola Checksum to ensure payload is good
    bool valid_fiw = validateMotorolaChecksum(fiw_raw);
    if(!valid_fiw)
    {
        debug_printf("FIW error: motorola checksum mismatch, returning to wait state\n");
        return FLEX_STATE_WAIT_FOR_RX;
    }

    // Process FIW data
    fiw_raw >>= 11; // Get rid of CRC + Parity
    frame->fiw.traffic = fiw_raw & 0x0F;
    frame->fiw.repeat = fiw_raw * 0x10;
    fiw_raw >>= 5; // shift off reserved bit, traffic, and repeat
    frame->fiw.frame = REVERSE_BITS_8((uint8_t)fiw_raw);
    fiw_raw >>= 4; // Shift off frame
    frame->fiw.cycle = REVERSE_BITS_8((uint8_t)(fiw_raw & 0xF0));

#ifdef DEBUG_FIW
    debug_printf("Decoded FIW: Traffic=%d, Repeat=%d, Frame=%d, cycle=%d\n",
        frame->fiw.traffic, frame->fiw.repeat, frame->fiw.frame, frame->fiw.cycle);
#endif

    return next_state;
}

void parse_for_additional_biws(flex_frame_t* frame)
{
    switch(frame->biw.eob_info)
    {
        case 3:
            if(validateWord(&(frame->blocks[0].word[3]), TASK_REPAIR_2 | TASK_VALIDATE_CHECKSUM))
            {
                process_biw_extra(frame->blocks[0].word[3]);
            }
            /* fall through */
        case 2:
            if(validateWord(&(frame->blocks[0].word[2]), TASK_REPAIR_2 | TASK_VALIDATE_CHECKSUM))
            {
                process_biw_extra(frame->blocks[0].word[2]);
            }
            /* fall through */
        case 1:
            if(validateWord(&(frame->blocks[0].word[1]), TASK_REPAIR_2 | TASK_VALIDATE_CHECKSUM))
            {
                process_biw_extra(frame->blocks[0].word[1]);
            }
            break;
        case 0:
#ifdef DEBUG_BIW
            debug_printf("No additional BIWs detected\n");
#endif
            break;
    }
}

void find_all_instruction_vectors(flex_frame_t* frame)
{
#if 0
// remove all the mappings for this frame
    clearMappings(frame->fiw.frame);
    void clearMappings(uint8_t curframe){
    // removes mappings for the current frame
    uint8_t count;
    for(count=0;count<MAX_MAPPINGS;count++){
        if(mapping[count]){
            if(mapping[count]->frame==curframe){
                ATOMIC_BLOCK(ATOMIC_FORCEON){
                    if(mapping[count]->addressp)free(mapping[count]->addressp);
                    free(mapping[count]);
                }
                mapping[count]=0;
            }
        }
    }
}


// make new mappings (process all instruction vectors)
    for(counter=0;counter<avcount;counter++){
        vect = decodeVector(*getWord(frame, counter+frame->biw.vectorstart),*getWord(frame, counter+frame->biw.addressstart));
        if(vect.type==VECT_INSTRUCTION)addMapping(vect.tempframe,vect.tempaddr,vect.address);
    }
uint8_t addMapping(uint8_t frame, uint8_t tempaddress, uint32_t address){
    uint8_t count;
    uint32_t* tempp;
    for(count=0;count<MAX_MAPPINGS;count++){
        if(mapping[count]){
            if((mapping[count]->frame==frame)&&(mapping[count]->tempaddress==tempaddress)){
                mapping[count]->addresscount++;

                // okay so this is a little convoluted, but here goes:
                tempp = mapping[count]->addressp; // save the pointer (temporarily
                ATOMIC_BLOCK(ATOMIC_FORCEON){
                    // attempt to reallocated the block
                    mapping[count]->addressp = realloc(mapping[count]->addressp, sizeof(uint32_t)*mapping[count]->addresscount);
                }
                // check if the reallocation succeeded
                if(mapping[count]->addressp==NULL){
                        // if it didnt, restore the old count, pointer and return immediately
                        mapping[count]->addresscount--;
                        mapping[count]->addressp = tempp;
                        return 0;
                } else {
                    // it succeeded, add the mapping
                    mapping[count]->addressp[(mapping[count]->addresscount)-1]=address;
                }

                #ifdef SERDEBUG
                    uart_puts_P("| RIC: ");ultoa(address-32768, buffer, 10);uart_puts(buffer);
                    uart_puts_P(" will join temporary address 0x");ultoa(tempaddress+0x01F7800, buffer, 16);uart_puts(buffer);
                    uart_puts_P(" for frame ");itoa(frame, buffer, 10);uart_puts(buffer);
                    uart_puts_P("\n\r");
                #endif
                return 1;
            }
        }
    }
    for(count=0;count<MAX_MAPPINGS;count++){
        if(!mapping[count]){
            ATOMIC_BLOCK(ATOMIC_FORCEON){
                mapping[count]=calloc(1,sizeof(struct mapping));
            }
            if(mapping[count]==NULL){
                return 0;
            }
            mapping[count]->tempaddress=tempaddress;
            mapping[count]->frame=frame;
            mapping[count]->addresscount=1;
            ATOMIC_BLOCK(ATOMIC_FORCEON){
                mapping[count]->addressp = calloc(1, sizeof(uint32_t));
            }
            if(mapping[count]->addressp==NULL){
                return 0;
            }
            #ifdef SERDEBUG
                uart_puts_P("| New mapping for temporary address 0x");ultoa(tempaddress+0x01F7800, buffer, 16);uart_puts(buffer);
                uart_puts_P(" frame ");itoa(frame, buffer, 10);uart_puts(buffer);
                uart_puts_P("\n\r");
                uart_puts_P("| RIC: ");ultoa(address-32768, buffer, 10);uart_puts(buffer);
                uart_puts_P(" will join temporary address 0x");ultoa(tempaddress+0x01F7800, buffer, 16);uart_puts(buffer);
                uart_puts_P(" for frame ");itoa(frame, buffer, 10);uart_puts(buffer);
                uart_puts_P("\n\r");
            #endif
            mapping[count]->addressp[0]=address;
            return 1;
        }
    }
    return 0;
}

void addMappingsToMessage(uint32_t address,uint8_t frame, struct message* msg){
    // this function takes a temporary address as argument, and finds all associated normal addresses. These addresses are then added to the message
    uint8_t count;
    uint32_t* tempp;
    for(count=0;count<MAX_MAPPINGS;count++){
        if(mapping[count]){
            if(mapping[count]->frame==frame){
                if(mapping[count]->tempaddress==(uint8_t)address){
                    tempp = msg->addresslist.addresspointer;
                    ATOMIC_BLOCK(ATOMIC_FORCEON){
                        // protected
                        msg->addresslist.addresspointer = realloc(msg->addresslist.addresspointer, (msg->addresslist.addresscount+mapping[count]->addresscount)*sizeof(uint32_t));
                    }
                    if(msg->addresslist.addresspointer==NULL){
                        msg->addresslist.addresspointer = tempp;
                    } else {
                        memcpy(msg->addresslist.addresspointer+(msg->addresslist.addresscount*sizeof(uint32_t)), mapping[count]->addressp, mapping[count]->addresscount*sizeof(uint32_t));
                        msg->addresslist.addresscount+=mapping[count]->addresscount;
                    }
                }
            }
        }
    }
}
#endif
}
