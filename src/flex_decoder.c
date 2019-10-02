#include "flex_decoder.h"
#include "am_util.h"
#include "flex_defs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/**************
 * Definitions *
 **************/

#define DEBUG
#ifdef DEBUG
#define debug_printf am_util_stdio_printf
#else
#define debug_printf(...)
#endif

// TODO: handle carry on case? (carry on = 1 - traffic overflow into next frame)

/*************
 * Prototypes *
 *************/

static void enqueue_message(flex_parsed_msg_t* msg, uint8_t id);

/***************
 * Declarations *
 ***************/

static timestamp_func_t get_timestamp_ = NULL;
static enqueue_func_t enqueue_msg_ = NULL;
static addr_filter_func_t filter_func_ = NULL;

/**********
 * Helpers *
 **********/

void enqueue_message(flex_parsed_msg_t* msg, uint8_t id)
{
	debug_printf("[To: %u] [@: %d/%d/%d %d:%d:%d] (fmt: %d) (len: %d)\n", msg->addr,
				 msg->timestamp.year, msg->timestamp.month, msg->timestamp.day, msg->timestamp.hour,
				 msg->timestamp.minute, msg->timestamp.second, msg->format, msg->length);
	if(msg->format != FLEX_FORMAT_BINARY)
	{
		debug_printf("Message: %s\n", msg->buffer);
	}

	if(enqueue_msg_)
	{
		bool result =
			enqueue_msg_(id, msg->addr, msg->timestamp, msg->format, msg->length, msg->buffer);
		assert(result == true); // else: failed to enqueue, we need to debug.
	}
	else
	{
		debug_printf("No enqueue function is registered, dropping message\n");
	}
}

/******************
 * Implementations *
 ******************/

uint32_t* getWord(flex_frame_t* frame, unsigned word)
{
	// TODO: verify:
	// return (uint32_t*)(&frame->blocks[word>>3].word[word & ((1U << 8) - 1)]);
	return &(frame->blocks[word / 8].word[word % 8]);
}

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
			get_timestamp_(&(msg.timestamp));
		}
		else
		{
			memset(&(msg.timestamp), 0, sizeof(msg.timestamp));
		}

		switch(vec.type)
		{
			case VECTOR_SHORT:
				decode_tone_msg(frame, &vec, counter + vector_start - 1, &msg);
				enqueue_message(&msg, frame->radio_id);
				break;
			case VECTOR_HEX:
				decode_binary_msg(frame, &vec, counter + vector_start - 1, &msg);
				enqueue_message(&msg, frame->radio_id);
				break;
			case VECTOR_NUMERIC_NO:
			case VECTOR_NUMERIC:
			case VECTOR_NUMERIC_FORMAT:
				decode_numeric_msg(frame, &vec, counter + vector_start - 1, &msg);
				enqueue_message(&msg, frame->radio_id);
				break;
			case VECTOR_ALPHA:
				validateWord(getWord(frame, vec.start), TASK_REPAIR_2);

				if(isAddressLong(vec.address))
				{
					// counter has already been adjusted for long addresses,
					// no need to +1 start, -1 length because of long address
					validateWord(getWord(frame, counter + vector_start), TASK_REPAIR_2);
					hdr = decode_alpha_header(*getWord(frame, counter + vector_start),
											  *getWord(frame, vec.start));
					decode_alpha_msg(frame, &hdr, vec.start, vec.length, &msg);
				}
				else
				{
					hdr = decode_alpha_header(*getWord(frame, vec.start),
											  *getWord(frame, vec.start + 1));

					// Now that we've parsed the header, advance vec.start +1 for the start of
					// the data payload, and then subtract 1 for length for the extra header word.
					decode_alpha_msg(frame, &hdr, vec.start + 1, vec.length - 1, &msg);
				}

				// Save message
				enqueue_message(&msg, frame->radio_id);
				break;
		}
	}
}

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
