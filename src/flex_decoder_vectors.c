#include "am_util.h"
#include "flex_decoder.h"
#include "flex_defs.h"
#include <assert.h>
#include <string.h>

// Debug address decoding statements
#define DEBUG_ADDRESS

// Debug decoding statements
#define DEBUG_DECODING

static uint8_t getWordValidity(flex_frame_t* frame, uint8_t word);

/**************
 * Definitions *
 **************/

#define DEBUG
#ifdef DEBUG
#define debug_printf am_util_stdio_printf
#else
#define debug_printf(...)
#endif

static unsigned const char flex_numeric_decode[17] = "0123456789 U -][";

/***********
 * Helpers *
 **********/

uint8_t getWordValidity(flex_frame_t* frame, uint8_t word)
{
	// Check that the word we're using is valid
	// The second half is an alternative to (1 << (word % 8))
	return (frame->blocks[word / 8].checksum) & (1 << (word % 8));
	// TODO: verify
	// return (frame->blocks[word >> 3].checksum) & (1 << (word & ((1U << 8) - 1)));
}

/******************
 * Implementations *
 ******************/

bool checkForLongAddress(flex_frame_t* frame, uint8_t addr_pos)
{
	bool result = false;

	uint32_t word1 = *getWord(frame, addr_pos);
	uint32_t word2 = *getWord(frame, addr_pos + 1);

	if(((word1 & FLEX_LONG_ADDRESS_CHECK_FIELD) == 0) &&
	   ((word2 & FLEX_LONG_ADDRESS_CHECK_FIELD) == FLEX_LONG_ADDRESS_CHECK_FIELD))
	{
		result = true;
	}

	return result;
}

bool isAddressLong(uint32_t address_decoded)
{
	return (address_decoded >= FLEX_LONG_ADDRESS_CAPCODE_MIN);
}

uint32_t decodeAddress(flex_frame_t* frame, uint8_t addr_pos)
{
	validateWord(getWord(frame, addr_pos), TASK_REPAIR_1 | TASK_REPAIR_2);
	validateWord(getWord(frame, addr_pos + 1), TASK_REPAIR_1 | TASK_REPAIR_2);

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

uint32_t shortBinaryToCapcode(uint32_t address)
{
	return address - SHORT_CAPCODE_CONVERSION;
}

uint32_t longBinaryToCapcode(uint32_t addr1, uint32_t addr2)
{
	uint32_t addr2_complement = (uint32_t)~addr2;
	// We have to truncate because we have bit 0x80000000 set, but it shouldn't be...
	return (((addr2_complement << 15) + LONG_CAPCODE_CONVERSION + addr1) & 0x7FFFFFFF);
}

flex_vector_t decodeVector(flex_frame_t* frame, uint32_t vector_start, uint32_t address)
{
	flex_vector_t vec;

	if(VALIDATE_FAIL ==
	   validateWord(getWord(frame, vector_start), TASK_VALIDATE_CHECKSUM | TASK_REPAIR_2))
	{
		debug_printf("Irreparable vector discarded: %d, value: 0x%x\n", vector_start,
					 *getWord(frame, vector_start));
		vec.type = VECTOR_NULL;
	}
	else
	{
		uint32_t vword = *getWord(frame, vector_start);
		vec.type = REVERSE_BITS_8((uint8_t)(vword >> 20)) & 0x7;
		vec.address = address;
		switch(vec.type)
		{
			case VECTOR_SHORT:
				break;
			case VECTOR_ALPHA:
			case VECTOR_HEX:
			case VECTOR_SECURE:
				vword >>= 10;
				vec.length = REVERSE_BITS_8((uint8_t)vword) & 0x7F;
				vword >>= 7;
				vec.start = REVERSE_BITS_8((uint8_t)vword) & 0x7F;
#ifdef DEBUG_DECODING
				debug_printf("MESSAGE location word: %d, length: %d\n", vec.start, vec.length);
#endif
				break;
			case VECTOR_NUMERIC_FORMAT:
			case VECTOR_NUMERIC_NO:
			case VECTOR_NUMERIC:
				vword >>= 10;
				vec.length = (REVERSE_BITS_8((uint8_t)vword) & 7) + 1;
				vword >>= 7;
				vec.start = REVERSE_BITS_8((uint8_t)vword) & 0x7F;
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
				debug_printf("TEMPADDR INSTRUCTION: addr=0x%x, frame=%d\n", vec.tempaddr,
							 vec.tempframe);
#endif
				break;
		}
	}

	return vec;
}

flex_alpha_msg_header_t decode_alpha_header(uint32_t first_word, uint32_t second_word)
{
	flex_alpha_msg_header_t hdr;

	hdr.word = first_word;
	hdr.fragmentcheck = REVERSE_BITS_8((uint8_t)(first_word >> 24)); // Reverse k0..k7
	hdr.fragmentcheck |= (uint16_t)(REVERSE_BITS_8((uint8_t)(first_word >> 16)) & 0x03)
						 << 8; // then k8..k9
	first_word >>= 4;
	hdr.maildrop = REVERSE_BITS_8((uint8_t)first_word) & 0x01;
	first_word >>= 1;
	hdr.retrieval = REVERSE_BITS_8((uint8_t)first_word) & 0x01;
	first_word >>= 6;
	hdr.messagenumber = REVERSE_BITS_8((uint8_t)first_word) & 0x3F;
	first_word >>= 2;
	hdr.fragmentnumber = REVERSE_BITS_8((uint8_t)first_word) & 0x03;
	first_word >>= 1;
	hdr.continued = REVERSE_BITS_8((uint8_t)first_word) & 0x01;

	// if this is the first fragment, decode the signature as well
	if(hdr.fragmentnumber == 3)
	{
		second_word >>= 24;
		hdr.signature = REVERSE_BITS_8((uint8_t)second_word) & 0x7F;
	}

	debug_printf("Alpha header: FRAGMENT=0x%x, FRAGMENT_CHECK=0x%x MSGNUM=%d, "
				 "MAILDROP=%d, CONT=%d, SIG=0x%x\n",
				 hdr.fragmentnumber, hdr.fragmentcheck, hdr.messagenumber, hdr.maildrop,
				 hdr.continued, hdr.signature);

	return hdr;
}

void decode_alpha_msg(flex_frame_t* frame, flex_alpha_msg_header_t* hdr, uint8_t start,
					  uint8_t length, flex_parsed_msg_t* msg)
{
	uint8_t word_count;
	uint8_t byte_count;

	assert(msg && hdr);

	msg->length = 0;
	msg->format = FLEX_FORMAT_ALPHANUMERIC;

	if(hdr->fragmentnumber == 0x03)
	{
		debug_printf("New message received.\n");
		// Offset by one byte for signature
		byte_count = 1;
	}
	else
	{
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

	if(msg->length < MAX_FLEX_MSG_BUF_LEN)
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

void decode_numeric_msg(flex_frame_t* frame, flex_vector_t* vec, uint8_t vec_index,
						flex_parsed_msg_t* msg)
{
	uint32_t current_word = 0;
	unsigned count = 4;
	unsigned start_offset = 0;
	unsigned bits_in_curr_word = 21;
	unsigned char digit;

	assert(frame && vec && msg);

	msg->length = 0;
	msg->format = FLEX_FORMAT_NUMERIC;

	if(isAddressLong(vec->address))
	{
		// Get first dataword from second vector word
		current_word = *getWord(frame, vec_index + 1);
		debug_printf("Raw first word (long address mode): 0x%x\n", current_word);
	}
	else
	{
		current_word = *getWord(frame, vec->start);
		debug_printf("Raw first word: 0x%x\n", current_word);
		start_offset++;
	}

	if(vec->type == VECTOR_NUMERIC_NO)
	{
		// TODO: check for special format bit?
		current_word <<= 10; // Skip 10 header bits for numbered numeric pages
		bits_in_curr_word -= 10;
	}
	else
	{
		current_word <<= 2; // shift off the two highest bits - check bits
		bits_in_curr_word -= 2;
	}

	// handle first word
	for(unsigned bit_in_word = 0; bit_in_word < bits_in_curr_word; bit_in_word++)
	{
		// Shift LSB from data word into digit
		digit = (digit >> 1) & 0x0F;
		if(current_word & 0x80000000)
		{
			digit ^= 0x08;
		}
		current_word <<= 1;
		if(--count == 0)
		{
			count = 4;
			msg->buffer[msg->length] = flex_numeric_decode[digit];
			msg->length++;
		}
	}

	// Get the second word if we are long...
	if(isAddressLong(vec->address))
	{
		current_word = *getWord(frame, vec->start);
	}
	else
	{
		current_word = *getWord(frame, vec->start + start_offset);
	}

	start_offset++;
	bits_in_curr_word = 21; // Reset for remaining words

	do
	{
		for(unsigned bit_in_word = 0; bit_in_word < bits_in_curr_word; bit_in_word++)
		{
			// Shift LSB from data word into digit
			digit = (digit >> 1) & 0x0F;
			if(current_word & 0x80000000)
			{
				digit ^= 0x08;
			}
			current_word <<= 1;
			if(--count == 0)
			{
				count = 4;
				msg->buffer[msg->length] = flex_numeric_decode[digit];
				msg->length++;
			}
		}

		current_word = *getWord(frame, vec->start + start_offset);
		start_offset++;
	} while(start_offset <= vec->length);

	if(msg->length < MAX_FLEX_MSG_BUF_LEN)
	{
		msg->buffer[msg->length] = 0; // NULL terminate, at least for printing.
		msg->length++;
	}
};

void decode_tone_msg(flex_frame_t* frame, flex_vector_t* vec, uint8_t vec_index,
					 flex_parsed_msg_t* msg)
{
	uint8_t tone_type;
	uint32_t word;
	uint8_t digit = 0;
	uint8_t count = 4;

	assert(frame && vec && msg);

	msg->length = 0;
	msg->format = FLEX_FORMAT_SHORT;

	word = *getWord(frame, vec_index);

	tone_type = word >> 17;
	tone_type = REVERSE_BITS_8(tone_type) & 0x3;

	switch(tone_type)
	{
		case 0:
			// Short numeric message
			word <<= 9;
			for(int bit_in_word = 0; bit_in_word < 12; bit_in_word++)
			{
				// Shift LSB from data word into digit
				digit = (digit >> 1) & 0x0F;
				if(word & 0x80000000)
				{
					digit ^= 0x08;
				}
				word <<= 1;
				if(--count == 0)
				{
					count = 4;
					msg->buffer[msg->length] = flex_numeric_decode[digit];
					msg->length++;
				}
			}

			if(isAddressLong(vec->address))
			{
				word = *getWord(frame, vec_index + 1);
				for(int bit_in_word = 0; bit_in_word < 21; bit_in_word++)
				{
					// Shift LSB from data word into digit
					digit = (digit >> 1) & 0x0F;
					if(word & 0x80000000)
					{
						digit ^= 0x08;
					}
					word <<= 1;
					if(--count == 0)
					{
						count = 4;
						msg->buffer[msg->length] = flex_numeric_decode[digit];
						msg->length++;
					}
				}
			}
			break;
		case 1:
			// Tone source: 8 sources + 9-30 spare bits
		case 2:
			// Tone source: 8 shources, 0-63 message num, 3-24 spare bits
		case 3:
			// Spare message type

			/* For now, we're just marking these as tone */
			debug_printf("Tone type %d not being parsed\n", tone_type);
			memcpy(msg->buffer, "tone", 4);
			msg->length = 4;
	}

	if(msg->length < MAX_FLEX_MSG_BUF_LEN)
	{
		msg->buffer[msg->length] = 0; // NULL terminate, at least for printing.
		msg->length++;
	}
}

void decode_binary_msg(flex_frame_t* frame, flex_vector_t* vec, uint8_t vec_index,
					   flex_parsed_msg_t* msg)
{
	bool continued = false;
	uint32_t current_word;
	uint32_t message_num;
	uint8_t fragment;
	bool __attribute__((unused)) retrieval = false;
	bool __attribute__((unused)) maildrop = false;
	uint8_t msg_type = 0;
	unsigned start_offset = 0;
	unsigned __attribute__((unused)) skip_bits = 0;
	unsigned __attribute__((unused)) bits_per_symbol = 1;
	unsigned __attribute__((unused)) signature;
	unsigned count = 8;
	unsigned char byte;

	assert(frame && vec && msg);

	if(isAddressLong(vec->address))
	{
		current_word = *getWord(frame, vec_index + 1);
	}
	else
	{
		current_word = *getWord(frame, vec->start);
		start_offset++;
	}

	msg->length = 0;
	msg->format = FLEX_FORMAT_BINARY;

	// TODO: something with check fragment?
	continued = (current_word >> 19) & 1;
	fragment = REVERSE_BITS_8((current_word >> 11)) & 0x3;
	message_num = REVERSE_BITS_8((current_word >> 9)) & 0x3F;

	debug_printf("Hex message, num: %d, fragment: 0x%x, continued: %d\n", message_num, fragment,
				 continued);

	// Get the second word
	if(isAddressLong(vec->address))
	{
		current_word = *getWord(frame, vec->start);
	}
	else
	{
		current_word = *getWord(frame, vec->start + start_offset);
	}

	start_offset++;

	if(fragment == 0x3)
	{
		// First message, we have some extra processing
		skip_bits = 4;
		retrieval = current_word & 0x80000000;
		maildrop = current_word & 0x40000000;
		msg_type = REVERSE_BITS_8((current_word >> 22)) & 0x3;
		bits_per_symbol = REVERSE_BITS_8((current_word >> 20)) & 0xF;
		signature = REVERSE_BITS_8((current_word >> 11));

		if(bits_per_symbol != 1)
		{
			debug_printf("WARNING: Bits-per-symbol is not being addressed for HEX. Raw bits are "
						 "sent in 8-bit chunks\n");
		}

		if(msg_type != 0)
		{
			debug_printf("WARNING: hex message type %d not being handled\n", msg_type);
		}

		// Message starts in next word
		current_word = *getWord(frame, vec->start + start_offset);
		start_offset++;
	}

	do
	{
		for(unsigned bit_in_word = 0; bit_in_word < 21; bit_in_word++)
		{
			// Shift LSB from data word into digit
			byte = (byte >> 1) & 0x0F;
			if(current_word & 0x80000000)
			{
				byte ^= 0x80;
			}
			current_word <<= 1;
			if(--count == 0)
			{
				count = 8;
				msg->buffer[msg->length] = byte;
				msg->length++;
			}
		}

		current_word = *getWord(frame, vec->start + start_offset);
		start_offset++;
	} while(start_offset <= vec->length);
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
