#include "flex_radio.h"
#include "../am_bsp_pins.h"
#include "am_util.h"
#include "ax/ax.h"
#include "ax/ax_debug.h"
#include "ax/ax_fifo.h"
#include "ax/ax_hw.h"
#include "ax/ax_params.h"
#include "ax/ax_reg.h"
#include "ax/ax_reg_values.h"
#include "flex_defs.h"
#include "flex_state_machine.h"
#include "hal/am_hal_gpio.h"
#include "spi.h"
#include "wsf_os.h"
#include "wsf_timer.h"
#include "wsf_types.h"
#include <assert.h>
#include <string.h>

/**************
 * Definitions *
 **************/

// Uncomment to print out register settings after initialization + RX Configuration
// Some register mismatches are expected, such as TX-related registers and DAC (We aren't messing
// with it)
//#define DEBUG_REGISTERS

// Uncomment to print raw packet information received by the radio
//\#define DEBUG_PACKETS

#define DEBUG
#ifdef DEBUG
#define debug_printf am_util_debug_printf
#else
#define debug_printf(...)
#endif

#define XTAL_FREQUENCY_HZ 16369000
#define RADIO0_FREQUENCY_HZ 929612500
#define RADIO1_FREQUENCY_HZ 152600000

#define MANTISSA_3_5_TO_AX_VAL(value) ((value & 0x1f) << ((value >> 5) & 0x7))
#define MANTISSA_4_4_TO_AX_VAL(value) (((value >> 4) & 0xf) << (value & 0xf))

/*************
 * Prototypes *
 *************/

static void radio0_configure();
static void radio1_configure();
static void radio0_spi_transfer(unsigned char* data, uint8_t size);
static void radio1_spi_transfer(unsigned char* data, uint8_t size);
static void radio0_init();
static void radio1_init();
static void radio0_irq_handler();
static void radio1_irq_handler();
static void radio0_handler(wsfEventMask_t event, wsfMsgHdr_t* pMsg);
static void radio1_handler(wsfEventMask_t event, wsfMsgHdr_t* pMsg);
static void print_packet(flex_radio_t radio, ax_packet* packet);
static flex_state_t radio_react(ax_config* config, flex_state_t curr_state, ax_packet* packet,
								unsigned* expected_rx_bytes);
static flex_state_t return_to_wait_state(ax_config* config);
static flex_state_t prepare_2fsk_rx(ax_config* config, flex_state_t curr_state,
									unsigned* expected_rx_bytes);
static flex_state_t prepare_4fsk_rx(ax_config* config, flex_state_t curr_state,
									unsigned* expected_rx_bytes);
static int flex_rx(ax_config* config, flex_payload_t* flex_payload, ax_packet* rx_pkt,
				   wsfTimer_t* timer, unsigned expected_rx_bytes, flex_state_t current_state);
static int flex_rx_2fsk(ax_config* config, ax_packet* rx_pkt, wsfTimer_t* timer,
						unsigned expected_rx_bytes);
static int flex_rx_4fsk(ax_config* config, flex_payload_t* flex_payload, ax_packet* rx_pkt,
						wsfTimer_t* timer, unsigned expected_rx_bytes);
static int flex_rx_4fsk_sync(ax_config* config, ax_packet* rx_pkt, wsfTimer_t* timer,
							 unsigned expected_rx_bytes);

/***************
 * Declarations *
 ***************/

static am_hal_iom_transfer_t radio0_transfer = {0};
static am_hal_iom_transfer_t radio1_transfer = {0};
static ax_config radio0_config = {0};
static ax_config radio1_config = {0};
static ax_packet radio0_rx_packet = {0};
static ax_packet radio1_rx_packet = {0};
static wsfHandlerId_t radio0_task_handle_ = 0;
static wsfHandlerId_t radio1_task_handle_ = 0;
static wsfTimer_t radio0_timer_ = {0};
static wsfTimer_t radio1_timer_ = {0};

static unsigned radio0_expected_rx_bytes = 0;
static unsigned radio1_expected_rx_bytes = 0;

static flex_payload_t radio0_flex_payload = {0};
static flex_payload_t radio1_flex_payload = {0};

static flex_state_t radio0_flex_state = FLEX_STATE_WAIT_FOR_RX;
static flex_state_t radio1_flex_state = FLEX_STATE_WAIT_FOR_RX;

const am_hal_gpio_pincfg_t RADIO0_IRQ_PINCFG = {
	.uFuncSel = AM_HAL_PIN_28_GPIO,
	.eDriveStrength = AM_HAL_GPIO_PIN_DRIVESTRENGTH_2MA,
	.eGPInput = AM_HAL_GPIO_PIN_INPUT_ENABLE,
	/* From Datasheet
	 * The AX5043 signals interrupts by asserting (driving high) its IRQ line.
	 * The interrupt line is level triggered, active high. Interrupts are acknowledged by
	 * removing the cause for the interrupt, i.e. by emptying or filling the FIFO.
	 */
	.eIntDir = AM_HAL_GPIO_PIN_INTDIR_LO2HI,
};

const am_hal_gpio_pincfg_t RADIO1_IRQ_PINCFG = {
	.uFuncSel = AM_HAL_PIN_40_GPIO,
	.eDriveStrength = AM_HAL_GPIO_PIN_DRIVESTRENGTH_2MA,
	.eGPInput = AM_HAL_GPIO_PIN_INPUT_ENABLE,
	/* From Datasheet
	 * The AX5043 signals interrupts by asserting (driving high) its IRQ line.
	 * The interrupt line is level triggered, active high. Interrupts are acknowledged by
	 * removing the cause for the interrupt, i.e. by emptying or filling the FIFO.
	 */
	.eIntDir = AM_HAL_GPIO_PIN_INTDIR_LO2HI,
};

static ax_modulation FSK2_MODULATION = {
	.modulation = AX_MODULATION_FSK | AX_MODULATION_HALFSPEED, // MODULATION=0x18 in example
	.encoding = AX_ENC_INV,
	.framing = AX_FRAMING_MODE_RAW_SOFT_BITS | AX_FRAMING_MODE_HDLC |
			   AX_FRAMING_ABORT, // 0x6 in example, 0x7 when RX on
	.shaping = AX_MODCFGF_FREQSHAPE_GAUSSIAN_BT_0_5, // From AXSEM Example, MODCFGF = 0x3
	.bitrate = 3200,
	.fec = 0,
	.power = 0, // TX Output power, we don't actually TX.
	.continuous = 0,
	/*
	 * For binary FLEX, fd is easy to discover, it is just 4800 Hz.
	 * Thus, h=2(4800)/1600 = 6 for 1600 bit/s, and h=3 for 3200 bit/s binary signaling.
	 * For 4FSK, fd is actually 1600 Hz, which is the deviation used for the two “inner” symbols.
	 * So, h=2 for 3200 bit/s and h=1 for 6400 bit/s quaternary signaling.
	 */
	.parameters = {.fsk = {.modulation_index = 3}},
	.fixed_packet_length = 8,
	.packet_chunk_size = 0xD, // From AXSEM Example
	.flex = true,
};

static const ax_params radio0_flex_params = {
	.perftuning_option = 2, // Apply FLEX perf tunings
	.fec_sync_dis = 0, // AXSEMI Example has PKTADDRCFG = 0x80 -> MSB First, no FEC_SYNC_DIS
					   // ONSEMI Example has AX5043_PKTADDRCFG = 0x20; -> FEC_SYNC_DIS is set
	.crc_skip_first = 0,
	.msb_first = 1,
	.addr_pos = 0,
	.match1_threshold = 0xA, // From AXSEM Example, ONSemi example had 6
	.match1_min = 2,
	.match1_pattern = FLEX_MATCH1_PATTERN,
	.match1_length = 0x8A, // From AXSem Example
	.match0_threshold = 0x1F, // From AXSEM Example, ONSemi example had 0x0F
	.match0_min = 0,
	.match0_pattern = FLEX_MATCH0_A_PATTERN,
	.match0_length = 0x1F, // FROM AXSEM Example
	.decimation = 0x0D, // Updated via RadioLab calculation
	.rx_data_rate = 0x0C4BE, // Updated via RadioLab calculation
	.max_rf_offset = 0x0772, // 0x4BE, // From AXSEM Example
	.fskd = 0x0428, // Updated via RadioLab calculation
	.ampl_filter = 0, // From AXSEM Example
	.iffreq = 0x04B1, // Updated via RadioLab calculation
	.rx_pll_boost_time = MANTISSA_3_5_TO_AX_VAL(0x33), // Updated via RadioLab calculation
	.rx_pll_settle_time = MANTISSA_3_5_TO_AX_VAL(0x14), // Updated via RadioLab calculation
	.rx_offset_acq_time = 0x00, // Updated via RadioLab calculation
	.rx_coarse_agc = MANTISSA_3_5_TO_AX_VAL(0x73), // Updated via RadioLab calculation
	.rx_agc_settling = MANTISSA_3_5_TO_AX_VAL(0x0), // From AX Example
	.rx_rssi_settling = MANTISSA_3_5_TO_AX_VAL(0x03), // Updated via RadioLab calculation
	.preamble_1_timeout = MANTISSA_3_5_TO_AX_VAL(
		0x0), // Updated via RadioLab calculation - TODO: but another run gave us 0x19...
	.preamble_2_timeout = MANTISSA_3_5_TO_AX_VAL(0x35), // From AX Example
	.rssi_abs_thr = 0xC6, // From AX Example
	.rssi_offset = 0x0, // TODO: tune this value
	.rssi_background_avg_time_constant = 0x02, // From AX Example
	.rssi_background_relative_thresh = 0x20, // From AX Example
	.pkt_misc_flags =
		AX_PKT_FLAGS_RSSI_UNITS_BIT_TIME | AX_PKT_FLAGS_AGC_UNITS_BIT_TIME, // AXSEM Example: 0x3
	.rx_param_sets[0] =
		{
			.agc_decay = 0xD, // Updated via RadioLab calculation
			.agc_attack = 6, // Updated via RadioLab calculation
			.agc_target = 0x84, // Updated via RadioLab calculation
			.time_gain = MANTISSA_4_4_TO_AX_VAL(0xCA), // Updated via RadioLab calculation
			.dr_gain = MANTISSA_4_4_TO_AX_VAL(0xC4), // Updated via RadioLab calculation
			.filter_idx =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.phase_gain =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.baseband_rg_phase_det = 0xF, // From AXSEM Example
			.baseband_rg_freq_det = 0x1F, // From AXSEM Example
			.rffreq_rg_phase_det = 0x8, // Updated via RadioLab calculation
			.rffreq_rg_freq_det = 0x8, // Updated via RadioLab calculation
			/*
			.amplflags =
				AX_AMPLGAIN_TRY_TO_CORRECT_AMPLITUDE_ON_AGC_JUMP, // FROM AXSEM Example, decomposed
																  // AMPLITUDEGAIN = 0x46
			*/
			.amplgain = 6, // Updated via RadioLab calculation: 0x06
			.freq_dev = 0,
			.fsk4_flags = AX_FOURFSK_ENABLE_DEVIATION_UPDATE, // Updated via RadioLab calculation
			.fsk4_decay = 6, // Updated via RadioLab calculation
		},
	.rx_param_sets[1] =
		{
			.agc_decay = 0xD, // Updated via RadioLab calculation
			.agc_attack = 6, // Updated via RadioLab calculation
			.agc_target = 0x84, // Updated via RadioLab calculation
			.time_gain = MANTISSA_4_4_TO_AX_VAL(0xC8), // Updated via RadioLab calculation
			.dr_gain = MANTISSA_4_4_TO_AX_VAL(0xC3), // Updated via RadioLab calculation
			.filter_idx =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.phase_gain =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.baseband_rg_phase_det = 0xF, // From AXSEM Example
			.baseband_rg_freq_det = 0x1F, // From AXSEM Example
			.rffreq_rg_phase_det = 0x8, // Updated via RadioLab calculation
			.rffreq_rg_freq_det = 0x8, // Updated via RadioLab calculation
			/*
			.amplflags =
				AX_AMPLGAIN_TRY_TO_CORRECT_AMPLITUDE_ON_AGC_JUMP, // FROM AXSEM Example, decomposed
																  // AMPLITUDEGAIN = 0x46
			*/
			.amplgain = 6, // FROM AXSEM Example, decomposed AMPLITUDEGAIN = 0x46
			.freq_dev = 0x012C, // Updated via RadioLab calculation
			.fsk4_flags = AX_FOURFSK_ENABLE_DEVIATION_UPDATE, // Updated via RadioLab calculation
			.fsk4_decay = 6, // Updated via RadioLab calculation
		},
	.rx_param_sets[3] =
		{
			.agc_decay =
				0xf, // From AXSEM Example: AGCGAIN = 0xFF, decomposed into attack and decay
			.agc_attack =
				0xf, // From AXSEM Example: AGCGAIN = 0xFF, decomposed into attack and decay
			.agc_target = 0x84, // Updated via RadioLab calculation
			.time_gain = MANTISSA_4_4_TO_AX_VAL(0xC7), // Updated via RadioLab calculation
			.dr_gain = MANTISSA_4_4_TO_AX_VAL(0xC2), // Updated via RadioLab calculation
			.filter_idx =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.phase_gain =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.baseband_rg_phase_det = 0xF, // From AXSEM Example
			.baseband_rg_freq_det = 0x1F, // From AXSEM Example
			.rffreq_rg_phase_det = 0xC, // Updated via RadioLab calculation
			.rffreq_rg_freq_det = 0xC, // Updated via RadioLab calculation
			/*
			.amplflags =
				AX_AMPLGAIN_TRY_TO_CORRECT_AMPLITUDE_ON_AGC_JUMP, // FROM AXSEM Example, decomposed
																  // AMPLITUDEGAIN = 0x46
			*/
			.amplgain = 6, // FROM AXSEM Example, decomposed AMPLITUDEGAIN = 0x46
			.freq_dev = 0x012C, // From AXSEM Example, second set of RX params
			.fsk4_flags = AX_FOURFSK_ENABLE_DEVIATION_UPDATE, // Updated via RadioLab calculation
			.fsk4_decay = 6, // Updated via RadioLab calculation
		},
};

static const ax_params radio1_flex_params = {
	.perftuning_option = 2, // Apply FLEX perf tunings
	.fec_sync_dis = 0, // AXSEMI Example has PKTADDRCFG = 0x80 -> MSB First, no FEC_SYNC_DIS
					   // ONSEMI Example has AX5043_PKTADDRCFG = 0x20; -> FEC_SYNC_DIS is set
	.crc_skip_first = 0,
	.msb_first = 1,
	.addr_pos = 0,
	.match1_threshold = 0xA, // From AXSEM Example, ONSemi example had 6
	.match1_min = 2,
	.match1_pattern = FLEX_MATCH1_PATTERN,
	.match1_length = 0x8A, // From AXSem Example
	.match0_threshold = 0x1F, // From AXSEM Example, ONSemi example had 0x0F
	.match0_min = 0,
	.match0_pattern = FLEX_MATCH0_A_PATTERN,
	.match0_length = 0x1F, // FROM AXSEM Example
	.decimation = 0x0D, // Updated via RadioLab calculation
	.rx_data_rate = 0x0C4BE, // Updated via RadioLab calculation
	.max_rf_offset = 0x0139, // Updated via Radiolab Calculation
	.fskd = 0x0428, // Updated via RadioLab calculation
	.ampl_filter = 0, // From AXSEM Example
	.iffreq = 0x04B1, // Updated via RadioLab calculation
	.rx_pll_boost_time = MANTISSA_3_5_TO_AX_VAL(0x33), // Updated via RadioLab calculation
	.rx_pll_settle_time = MANTISSA_3_5_TO_AX_VAL(0x14), // Updated via RadioLab calculation
	.rx_offset_acq_time = 0x00, // Updated via RadioLab calculation
	.rx_coarse_agc = MANTISSA_3_5_TO_AX_VAL(0x73), // Updated via RadioLab calculation
	.rx_agc_settling = MANTISSA_3_5_TO_AX_VAL(0x0), // From AX Example
	.rx_rssi_settling = MANTISSA_3_5_TO_AX_VAL(0x03), // Updated via RadioLab calculation
	.preamble_1_timeout = MANTISSA_3_5_TO_AX_VAL(
		0x0), // Updated via RadioLab calculation - TODO: but another run gave us 0x19...
	.preamble_2_timeout = MANTISSA_3_5_TO_AX_VAL(0x35), // From AX Example
	.rssi_abs_thr = 0xC6, // From AX Example
	.rssi_offset = 0x0, // TODO: tune this value
	.rssi_background_avg_time_constant = 0x02, // From AX Example
	.rssi_background_relative_thresh = 0x20, // From AX Example
	.pkt_misc_flags =
		AX_PKT_FLAGS_RSSI_UNITS_BIT_TIME | AX_PKT_FLAGS_AGC_UNITS_BIT_TIME, // AXSEM Example: 0x3
	.rx_param_sets[0] =
		{
			.agc_decay = 0xD, // Updated via RadioLab calculation
			.agc_attack = 6, // Updated via RadioLab calculation
			.agc_target = 0x84, // Updated via RadioLab calculation
			.time_gain = MANTISSA_4_4_TO_AX_VAL(0xCA), // Updated via RadioLab calculation
			.dr_gain = MANTISSA_4_4_TO_AX_VAL(0xC4), // Updated via RadioLab calculation
			.filter_idx =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.phase_gain =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.baseband_rg_phase_det = 0xF, // From AXSEM Example
			.baseband_rg_freq_det = 0x1F, // From AXSEM Example
			.rffreq_rg_phase_det = 0x8, // Updated via RadioLab calculation
			.rffreq_rg_freq_det = 0x8, // Updated via RadioLab calculation
			/*
			.amplflags =
				AX_AMPLGAIN_TRY_TO_CORRECT_AMPLITUDE_ON_AGC_JUMP, // FROM AXSEM Example, decomposed
																  // AMPLITUDEGAIN = 0x46
			*/
			.amplgain = 6, // Updated via RadioLab calculation: 0x06
			.freq_dev = 0,
			.fsk4_flags = AX_FOURFSK_ENABLE_DEVIATION_UPDATE, // Updated via RadioLab calculation
			.fsk4_decay = 6, // Updated via RadioLab calculation
		},
	.rx_param_sets[1] =
		{
			.agc_decay = 0xD, // Updated via RadioLab calculation
			.agc_attack = 6, // Updated via RadioLab calculation
			.agc_target = 0x84, // Updated via RadioLab calculation
			.time_gain = MANTISSA_4_4_TO_AX_VAL(0xC8), // Updated via RadioLab calculation
			.dr_gain = MANTISSA_4_4_TO_AX_VAL(0xC3), // Updated via RadioLab calculation
			.filter_idx =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.phase_gain =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.baseband_rg_phase_det = 0xF, // From AXSEM Example
			.baseband_rg_freq_det = 0x1F, // From AXSEM Example
			.rffreq_rg_phase_det = 0x8, // Updated via RadioLab calculation
			.rffreq_rg_freq_det = 0x8, // Updated via RadioLab calculation
			/*
			.amplflags =
				AX_AMPLGAIN_TRY_TO_CORRECT_AMPLITUDE_ON_AGC_JUMP, // FROM AXSEM Example, decomposed
																  // AMPLITUDEGAIN = 0x46
			*/
			.amplgain = 6, // FROM AXSEM Example, decomposed AMPLITUDEGAIN = 0x46
			.freq_dev = 0x012C, // Updated via RadioLab calculation
			.fsk4_flags = AX_FOURFSK_ENABLE_DEVIATION_UPDATE, // Updated via RadioLab calculation
			.fsk4_decay = 6, // Updated via RadioLab calculation
		},
	.rx_param_sets[3] =
		{
			.agc_decay =
				0xf, // From AXSEM Example: AGCGAIN = 0xFF, decomposed into attack and decay
			.agc_attack =
				0xf, // From AXSEM Example: AGCGAIN = 0xFF, decomposed into attack and decay
			.agc_target = 0x84, // Updated via RadioLab calculation
			.time_gain = MANTISSA_4_4_TO_AX_VAL(0xC7), // Updated via RadioLab calculation
			.dr_gain = MANTISSA_4_4_TO_AX_VAL(0xC2), // Updated via RadioLab calculation
			.filter_idx =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.phase_gain =
				3, // From AXSEM Example: PHASEGAIN = 0xC3, decomposed into filter idx and gain
			.baseband_rg_phase_det = 0xF, // From AXSEM Example
			.baseband_rg_freq_det = 0x1F, // From AXSEM Example
			.rffreq_rg_phase_det = 0xC, // Updated via RadioLab calculation
			.rffreq_rg_freq_det = 0xC, // Updated via RadioLab calculation
			/*
			.amplflags =
				AX_AMPLGAIN_TRY_TO_CORRECT_AMPLITUDE_ON_AGC_JUMP, // FROM AXSEM Example, decomposed
																  // AMPLITUDEGAIN = 0x46
			*/
			.amplgain = 6, // FROM AXSEM Example, decomposed AMPLITUDEGAIN = 0x46
			.freq_dev = 0x012C, // From AXSEM Example, second set of RX params
			.fsk4_flags = AX_FOURFSK_ENABLE_DEVIATION_UPDATE, // Updated via RadioLab calculation
			.fsk4_decay = 6, // Updated via RadioLab calculation
		},
};

/**********
 * Helpers *
 **********/

/* From Datasheet
 * Interrupts are acknowledged by removing the cause for the interrupt,
 * i.e. by emptying or filling the FIFO.
 */
void radio0_irq_handler()
{
	am_hal_gpio_interrupt_disable(AM_HAL_GPIO_BIT(RADIO0_IRQ_PIN));

	if(radio0_task_handle_)
	{
		WsfSetEvent(radio0_task_handle_, WSF_HANDLER_EVENT);
	}
	else
	{
		radio0_rx();
	}

	am_hal_gpio_interrupt_clear(AM_HAL_GPIO_BIT(RADIO0_IRQ_PIN));
	am_hal_gpio_interrupt_enable(AM_HAL_GPIO_BIT(RADIO0_IRQ_PIN));
}

/* From Datasheet
 * Interrupts are acknowledged by removing the cause for the interrupt,
 * i.e. by emptying or filling the FIFO.
 */
void radio1_irq_handler()
{
	am_hal_gpio_interrupt_disable(AM_HAL_GPIO_BIT(RADIO1_IRQ_PIN));

	if(radio1_task_handle_)
	{
		WsfSetEvent(radio1_task_handle_, WSF_HANDLER_EVENT);
	}
	else
	{
		radio1_rx();
	}

	am_hal_gpio_interrupt_clear(AM_HAL_GPIO_BIT(RADIO1_IRQ_PIN));
	am_hal_gpio_interrupt_enable(AM_HAL_GPIO_BIT(RADIO1_IRQ_PIN));
}

void radio0_handler(wsfEventMask_t event, wsfMsgHdr_t* pMsg)
{
	if(event == WSF_HANDLER_EVENT)
	{
		radio0_rx();
	}
	else
	{
		// Assume timeout and reset state
		debug_printf("Radio0 Timeout Occurred: Resetting to wait state\n");
		radio0_flex_state = return_to_wait_state(&radio0_config);
	}
}

void radio1_handler(wsfEventMask_t event, wsfMsgHdr_t* pMsg)
{
	if(event == WSF_HANDLER_EVENT)
	{
		radio1_rx();
	}
	else
	{
		// Assume timeout and reset state
		debug_printf("Radio1 Timeout Occurred: Resetting to wait state\n");
		radio1_flex_state = return_to_wait_state(&radio1_config);
	}
}

#if 0
void configure_flex_pattern_match_a_secondhalf(ax_config* config)
{
	ax_hw_write_register_32(config, AX_REG_MATCH0PAT,
                             (FLEX_ASECONDHALF << 16) | FLEX_AFIRSTHALF);
	ax_hw_write_register_8(config, AX_REG_MATCH0LEN, 0x0F);
}
#endif

void radio0_init()
{
	radio0_task_handle_ = WsfOsSetNextHandler(radio0_handler);
	radio0_timer_.handlerId = radio0_task_handle_;

	radio0_configure();

	int r = ax_init(&radio0_config);
	if(r != AX_INIT_OK)
	{
		debug_printf("UHF Radio initialization failed (%d). "
					 "Flex messaging will be disabled for this radio.\n",
					 r);
		radio0_task_handle_ = 0;
		radio0_timer_.handlerId = 0;
		return;
	}

	ax_set_pinfunc_irq(&radio0_config, 0x3); // use as IRQ pin, value provided by AX example
	ax_custom_params(&radio0_config, &FSK2_MODULATION, &radio0_flex_params);
	ax_fifo_clear(&radio0_config);
	ax_rx_on(&radio0_config, &FSK2_MODULATION);
	ax_hw_write_register_16(&radio0_config, AX_REG_IRQMASK, AX_IRQMFIFONOTEMPTY);
	ax_hw_write_register_24(&radio0_config, AX_REG_FSKDEV,
							0x1338); // Updated from RadioLab calculation

	// We configure GPIO after we configure AX radio RX to avoid interrupting initialization with
	// rx_packet() calls NVIC_SetPriority(GPIO_IRQn, NVIC_configMAX_SYSCALL_INTERRUPT_PRIORITY);
	am_hal_gpio_interrupt_register(RADIO0_IRQ_PIN, radio0_irq_handler);
	am_hal_gpio_pinconfig(RADIO0_IRQ_PIN, RADIO0_IRQ_PINCFG);
	am_hal_gpio_interrupt_clear(AM_HAL_GPIO_BIT(RADIO0_IRQ_PIN));
	am_hal_gpio_interrupt_enable(AM_HAL_GPIO_BIT(RADIO0_IRQ_PIN));
	NVIC_EnableIRQ(GPIO_IRQn);

	debug_printf("UHF Radio Initialized\n");

#ifdef DEBUG_REGISTERS
	debug_printf("UHF Radio Registers:\n");
	ax_check_radio0_registers_after_rx_on(&radio0_config);
#endif
}

void radio1_init()
{
	radio1_task_handle_ = WsfOsSetNextHandler(radio1_handler);
	radio1_timer_.handlerId = radio1_task_handle_;

	radio1_configure();
	int r = ax_init(&radio1_config);
	if(r != AX_INIT_OK)
	{
		debug_printf("VHF Radio initialization failed (%d). "
					 "Flex messaging will be disabled for this radio.\n",
					 r);
		radio1_task_handle_ = 0;
		radio1_timer_.handlerId = 0;
		return;
	}

	ax_set_pinfunc_irq(&radio1_config, 0x3); // use as IRQ pin, value provided by AX example
	ax_custom_params(&radio1_config, &FSK2_MODULATION, &radio1_flex_params);
	ax_fifo_clear(&radio1_config);
	ax_hw_write_register_16(&radio1_config, AX_REG_IRQMASK, AX_IRQMFIFONOTEMPTY);
	ax_rx_on(&radio1_config, &FSK2_MODULATION);

	// We configure GPIO after we configure AX radio RX to avoid interrupting initialization with
	// rx_packet() calls NVIC_SetPriority(GPIO_IRQn, NVIC_configMAX_SYSCALL_INTERRUPT_PRIORITY);
	am_hal_gpio_interrupt_register(RADIO1_IRQ_PIN, radio1_irq_handler);
	am_hal_gpio_pinconfig(RADIO1_IRQ_PIN, RADIO1_IRQ_PINCFG);
	am_hal_gpio_interrupt_clear(AM_HAL_GPIO_BIT(RADIO1_IRQ_PIN));
	am_hal_gpio_interrupt_enable(AM_HAL_GPIO_BIT(RADIO1_IRQ_PIN));
	NVIC_EnableIRQ(GPIO_IRQn);

	debug_printf("VHF Radio Initialized\n");

#ifdef DEBUG_REGISTERS
	debug_printf("VHF Radio Registers:\n");
	ax_check_radio1_registers_after_rx_on(&radio1_config);
#endif
}

void radio0_configure()
{
	radio0_flex_payload.radio_id = 0;

	/// Configure AX Radio
	radio0_config.clock_source = AX_CLOCK_SOURCE_TCXO;
	radio0_config.f_xtal = XTAL_FREQUENCY_HZ;
	radio0_config.load_capacitance = 0; // AXSEMI Example sets this to 0
	radio0_config.synthesiser.A.frequency = RADIO0_FREQUENCY_HZ;
	radio0_config.synthesiser.B.frequency = RADIO0_FREQUENCY_HZ;
	radio0_config.synthesiser.A.rfdiv = AX_RFDIV_0;
	radio0_config.synthesiser.B.rfdiv = AX_RFDIV_0;
	radio0_config.synthesiser.vco_type = AX_VCO_INTERNAL;
	radio0_config.synthesiser.params.loop = AX_PLLLOOP_INTERNAL_FILTER_BW_500_KHZ |
											AX_PLLLOOP_FILTER_ENABLE_EXTERNAL |
											AX_PLLLOOP_FILTER_DIRECT; // From AXSEMI Example
	radio0_config.synthesiser.params.charge_pump_current = 8;
	radio0_config.synthesiser.params.pll_vco_current =
		AX_PLLVCOI_ENABLE_MANUAL | 0x16; // Updated via RadioLab Calculation
	radio0_config.synthesiser.params.f34 = 0xA;

	radio0_config.spi_transfer = radio0_spi_transfer;
	radio0_config.pkt_store_flags = AX_PKT_STORE_RSSI | AX_PKT_STORE_RF_OFFSET;
	radio0_config.pllrngclk_div = AX_PLLRNGCLK_DIV_2048;
	radio0_config.pkt_accept_flags = AX_PKT_ACCEPT_MULTIPLE_CHUNKS;

	/// Configure persistent SPI transfer settings
	radio0_transfer.uPeerInfo.ui32SpiChipSelect = RADIO0_CS_CHANNEL;
	radio0_transfer.eDirection = AM_HAL_IOM_FULLDUPLEX;
	radio0_transfer.bContinue = false;
}

void radio1_configure()
{
	radio0_flex_payload.radio_id = 1;

	/// Configure AX Radio
	radio1_config.clock_source = AX_CLOCK_SOURCE_TCXO;
	radio1_config.f_xtal = XTAL_FREQUENCY_HZ;
	radio1_config.load_capacitance = 0; // AXSEMI Example sets this to 0
	radio1_config.synthesiser.A.frequency = RADIO1_FREQUENCY_HZ;
	radio1_config.synthesiser.B.frequency = RADIO1_FREQUENCY_HZ;
	radio1_config.synthesiser.A.rfdiv = AX_RFDIV_0;
	radio1_config.synthesiser.B.rfdiv = AX_RFDIV_0;
	radio0_config.synthesiser.vco_type = AX_VCO_INTERNAL_EXTERNAL_INDUCTOR;
	radio1_config.synthesiser.params.loop =
		AX_PLLLOOP_INTERNAL_FILTER_BW_200_KHZ |
		AX_PLLLOOP_FILTER_ENABLE_EXTERNAL; // From RadioLab calculation
	radio1_config.synthesiser.params.charge_pump_current = 0x10; // From RadioLab calculation
	radio1_config.synthesiser.params.pll_vco_current =
		AX_PLLVCOI_ENABLE_MANUAL | 0x17; // AXSEMI Sets x97
	radio1_config.synthesiser.params.f34 = 0xA;

	radio1_config.spi_transfer = radio1_spi_transfer;
	radio1_config.pkt_store_flags = AX_PKT_STORE_RSSI | AX_PKT_STORE_RF_OFFSET;
	radio1_config.pllrngclk_div = AX_PLLRNGCLK_DIV_2048;
	radio1_config.pkt_accept_flags = AX_PKT_ACCEPT_MULTIPLE_CHUNKS;

	/// Configure persistent SPI transfer settings
	radio1_transfer.uPeerInfo.ui32SpiChipSelect = RADIO1_CS_CHANNEL;
	radio1_transfer.eDirection = AM_HAL_IOM_FULLDUPLEX;
	radio1_transfer.bContinue = false;
}

void radio0_spi_transfer(unsigned char* data, uint8_t size)
{
	radio0_transfer.ui32NumBytes = size;
	radio0_transfer.pui32TxBuffer = (uint32_t*)data;
	radio0_transfer.pui32RxBuffer = (uint32_t*)data;

	am_hal_gpio_state_write(AM_BSP_GPIO_IOM0_CS, AM_HAL_GPIO_OUTPUT_CLEAR);
	uint32_t r = spi_transfer(&radio0_transfer);
	am_hal_gpio_state_write(AM_BSP_GPIO_IOM0_CS, AM_HAL_GPIO_OUTPUT_SET);
	assert(r == 0);
}

void radio1_spi_transfer(unsigned char* data, uint8_t size)
{
	radio1_transfer.ui32NumBytes = size;
	radio1_transfer.pui32TxBuffer = (uint32_t*)data;
	radio1_transfer.pui32RxBuffer = (uint32_t*)data;

	am_hal_gpio_state_write(AM_BSP_GPIO_IOM0_CS3, AM_HAL_GPIO_OUTPUT_CLEAR);
	uint32_t r = spi_transfer(&radio1_transfer);
	am_hal_gpio_state_write(AM_BSP_GPIO_IOM0_CS3, AM_HAL_GPIO_OUTPUT_SET);
	assert(r == 0);
}

void print_packet(flex_radio_t radio, ax_packet* packet)
{
	assert(packet);

	debug_printf("Packet received on radio %d: Length: %u, RSSI: %d, Freq Offset: %d Hz\n", radio,
				 packet->length, packet->rssi, packet->rffreqoffs);

	debug_printf("Payload:");
	for(unsigned i = 0; i < packet->length; i++)
	{
		debug_printf(" 0x%02x", packet->data[i]);
	}

	debug_printf("\n");
}

flex_state_t return_to_wait_state(ax_config* config)
{
	ax_hw_write_register_16(&radio0_config, AX_REG_IRQMASK, 0); // Disable IRQs
	ax_hw_write_register_8(config, AX_REG_MODULATION, AX_MODULATION_FSK | AX_MODULATION_HALFSPEED);
	ax_hw_write_register_8(config, AX_REG_RXPARAMSETS, 0xF4);
	ax_hw_write_register_8(config, AX_REG_PKTCHUNKSIZE, 0xD);
	ax_hw_write_register_8(config, AX_REG_PKTLENCFG, 0x0);
	ax_hw_write_register_32(config, AX_REG_MATCH0PAT, FLEX_MATCH0_A_PATTERN);
	ax_hw_write_register_8(config, AX_REG_MATCH0LEN, 0x1f); // From AXSem Example
	ax_hw_write_register_8(config, AX_REG_MATCH0MAX, 0x1f); // From AXSem Example
	ax_hw_write_register_8(config, AX_REG_FRAMING,
						   AX_FRAMING_MODE_RAW_SOFT_BITS | AX_FRAMING_MODE_HDLC | AX_FRAMING_ABORT);
	ax_hw_write_register_8(config, AX_REG_PKTLENOFFSET, FSK2_MODULATION.fixed_packet_length);
	ax_hw_write_register_8(config, 0xF72, 0x0); // From AXSemi Example
	ax_fifo_clear(config);
	ax_hw_write_register_16(&radio0_config, AX_REG_IRQMASK, AX_IRQMFIFONOTEMPTY); // Renable IRQ

	return FLEX_STATE_WAIT_FOR_RX;
}

flex_state_t prepare_2fsk_rx(ax_config* config, flex_state_t curr_state,
							 unsigned* expected_rx_bytes)
{
	if(curr_state == FLEX_STATE_2FSK_PREPARE_RX_AT_3200_BPS)
	{
		*expected_rx_bytes = RX_LENGTH_3200BPS;
		ax_hw_write_register_8(config, AX_REG_MODULATION,
							   AX_MODULATION_FSK); // Disable the HALFSPEED flag for 3200bps
		ax_hw_write_register_32(config, AX_REG_MATCH0PAT, FLEX_MATCH0_C_3200BPS_PATTERN);
		ax_hw_write_register_8(
			config, AX_REG_MATCH0LEN,
			31); // +4 from AXSem example, to get rid of 4 B sync bits from message
		ax_hw_write_register_8(config, AX_REG_MATCH0MAX,
							   24); // Adjusted from AXSem example to get rid of extra sync bits
	}
	else
	{
		// 1600 bps
		*expected_rx_bytes = RX_LENGTH_1600BPS;
		ax_hw_write_register_32(config, AX_REG_MATCH0PAT, FLEX_MATCH0_C_PATTERN);
		ax_hw_write_register_8(
			config, AX_REG_MATCH0LEN,
			19); // +4 from AXSem example, to get rid of 4 B sync bits from message
		ax_hw_write_register_8(config, AX_REG_MATCH0MAX, 0xf); // From AXSem Example
	}

	ax_hw_write_register_8(config, AX_REG_RXPARAMSETS, 0xFF);
	ax_hw_write_register_8(config, AX_REG_PKTCHUNKSIZE, AX_PKT_MAXIMUM_CHUNK_SIZE_32_BYTES);
	ax_hw_write_register_8(config, AX_REG_PKTLENCFG,
						   0xf); // Disable packet end detection // TODO: magic word???
	ax_hw_write_register_8(config, AX_REG_PKTLENOFFSET, FSK2_MODULATION.fixed_packet_length + 4);
	ax_fifo_clear(config);

	return FLEX_STATE_2FSK_RX;
}

flex_state_t prepare_4fsk_rx(ax_config* config, flex_state_t curr_state,
							 unsigned* expected_rx_bytes)
{
	flex_state_t next_state;

	if(curr_state == FLEX_STATE_4FSK_PREPARE_RX_6400_BPS)
	{
		ax_hw_write_register_8(config, AX_REG_MODULATION,
							   AX_MODULATION_FSK); // Disable the HALFSPEED flag for 6400bps
		*expected_rx_bytes = FSK4_SYNC_BYTES_6400BPS; // This is for the Sync RX
		next_state = FLEX_STATE_4FSK_SYNC_6400BPS;
	}
	else
	{
		*expected_rx_bytes = FSK4_SYNC_BYTES_3200BPS; // This is for the Sync RX
		next_state = FLEX_STATE_4FSK_SYNC_3200BPS;
	}

	ax_hw_write_register_8(config, 0xF72, 0x06); // From AXSemi Example
	ax_hw_write_register_8(config, AX_REG_PKTCHUNKSIZE, AX_PKT_MAXIMUM_CHUNK_SIZE_16_BYTES);
	ax_fifo_clear(config);
	ax_hw_write_register_8(config, AX_REG_FRAMING,
						   AX_FRAMING_MODE_RAW_SOFT_BITS | AX_FRAMING_ABORT);

	return next_state;
}

flex_state_t radio_react(ax_config* config, flex_state_t curr_state, ax_packet* packet,
						 unsigned* expected_rx_bytes)
{
	// We only need to handle specific situations
	flex_state_t next_state = curr_state;
	uint8_t count;

	*expected_rx_bytes = 0;

	switch(curr_state)
	{
		case FLEX_STATE_PREPARE_FOR_RX:
			debug_printf("Returning to Wait State\n");
			// next_state = FLEX_STATE_WAIT_FOR_RX;
			// ax_rx_on(config, &FSK2_MODULATION);
			next_state = return_to_wait_state(config);
			break;
		case FLEX_STATE_2FSK_PREPARE_RX_AT_3200_BPS:
		case FLEX_STATE_2FSK_PREPARE_RX_AT_1600_BPS:
			next_state = prepare_2fsk_rx(config, curr_state, expected_rx_bytes);
			// TODO: not only radio0!
			WsfTimerStartMs(&radio0_timer_, 250);
			break;
		case FLEX_STATE_4FSK_PREPARE_RX_6400_BPS:
		case FLEX_STATE_4FSK_PREPARE_RX_3200_BPS:
			next_state = prepare_4fsk_rx(config, curr_state, expected_rx_bytes);
			break;
		case FLEX_STATE_4FSK_SYNCED_6400BPS:
			*expected_rx_bytes = RX_LENGTH_6400BPS;
			/* fall through */
		case FLEX_STATE_4FSK_SYNCED_3200BPS:
			if(*expected_rx_bytes == 0)
			{
				// Don't overwrite 6400's setting
				*expected_rx_bytes =
					RX_LENGTH_4FSK_3200BPS; // TODO: confirm - from AXSem Example... Seems low?
			}

			ax_hw_write_register_8(config, AX_REG_PKTCHUNKSIZE,
								   AX_PKT_MAXIMUM_CHUNK_SIZE_128_BYTES);

			// Adjust packet location and payload size based on what we received during
			// the sync process
			count = packet->data[0];
			packet->length = count;
			memmove(packet->data, &packet->data[1], count);
			debug_printf("After 4FSK sync, we preserved the following %d calculated data values:\n",
						 count);
			for(int i = 0; i < count; i++)
			{
				debug_printf("0x%x ", packet->data[i]);
			}
			debug_printf("\n");
			next_state = FLEX_STATE_4FSK_RX;
			break;
		default:
			// We only need to handle specific intermediary modes
			break;
	}

	return next_state;
}

/**
 * Reads packets from the FIFO
 */
int flex_rx(ax_config* config, flex_payload_t* flex_payload, ax_packet* rx_pkt, wsfTimer_t* timer,
			unsigned expected_rx_bytes, flex_state_t current_state)
{
	int r = -1;

	switch(current_state)
	{
		case FLEX_STATE_WAIT_FOR_RX:
			return ax_rx_packet(config, rx_pkt);
		case FLEX_STATE_2FSK_RX:
			return flex_rx_2fsk(config, rx_pkt, timer, expected_rx_bytes);
		case FLEX_STATE_4FSK_SYNC_3200BPS:
		case FLEX_STATE_4FSK_SYNC_6400BPS:
			return flex_rx_4fsk_sync(config, rx_pkt, timer, expected_rx_bytes);
		case FLEX_STATE_4FSK_RX:
			return flex_rx_4fsk(config, flex_payload, rx_pkt, timer, expected_rx_bytes);
		default:
			// return error
			break;
	}

	return r;
}

int flex_rx_2fsk(ax_config* config, ax_packet* rx_pkt, wsfTimer_t* timer,
				 unsigned expected_rx_bytes)
{
	ax_rx_chunk rx_chunk;
	uint16_t pkt_wr_index = 0;
	uint16_t length;

	/* compile parts of the pkt structure, 0x80 is flag for the data itself */
	uint8_t pkt_parts_list = (config->pkt_store_flags & 0x1E) | 0x80;
	uint8_t pkt_parts = 0;

	while(1)
	{
		/* Check if FIFO is not empty */
		if(ax_fifo_rx_data(config, &rx_chunk))
		{
			WsfTimerStop(timer); // TODO: Refactor so this is only called once per transfer

			/* Got something from FIFO */
			switch(rx_chunk.chunk_t)
			{
				case AX_FIFO_CHUNK_DATA:
					length = rx_chunk.chunk.data.length;
					if((pkt_wr_index == 0) &&
					   !(rx_chunk.chunk.data.flags & AX_FIFO_RXDATA_PKTSTART))
					{
						/* we're trying to start a packet, but that wasn't a packet start */
						break; /* discard */
					}

					/* if the current chunk would overflow packet data buffer, discard */
					if((pkt_wr_index + length) > AX_PACKET_MAX_DATA_LENGTH)
					{
						return 0;
					}

					/* copy in this chunk */
					memcpy(rx_pkt->data + pkt_wr_index, rx_chunk.chunk.data.data + 1, length);
					pkt_wr_index += length;

					/* are we done for this packet */
					if(rx_chunk.chunk.data.flags & AX_FIFO_RXDATA_PKTEND)
					{
						rx_pkt->length = pkt_wr_index;
						pkt_parts |= 0x80;
					}
					else if(pkt_wr_index >= expected_rx_bytes)
					{
						rx_pkt->length = expected_rx_bytes;
						pkt_parts |= 0x80;
						return 1;
					}
					break;

				case AX_FIFO_CHUNK_RSSI:
					// debug_printf("rssi %d dB\n", rx_chunk.chunk.rssi);
					rx_pkt->rssi = rx_chunk.chunk.rssi;
					pkt_parts |= AX_PKT_STORE_RSSI;
					break;

				case AX_FIFO_CHUNK_RFFREQOFFS:
					// debug_printf("rf offset %d Hz\n", rx_chunk.chunk.rffreqoffs);
					rx_pkt->rffreqoffs = rx_chunk.chunk.rffreqoffs;
					pkt_parts |= AX_PKT_STORE_RF_OFFSET;
					break;

				case AX_FIFO_CHUNK_FREQOFFS:
					// debug_printf("freq offset %f \n", offset / (1 << 16));
					pkt_parts |= AX_PKT_STORE_FREQUENCY_OFFSET;
					break;

				case AX_FIFO_CHUNK_DATARATE:
					/* todo process datarate */
					pkt_parts |= AX_PKT_STORE_DATARATE_OFFSET;
					break;
				default:
					break;
			}

			if(pkt_parts == pkt_parts_list)
			{
				/* we have all the parts for a packet */
				return 1;
			}
		}
		else if(pkt_wr_index == 0)
		{
			/* nothing to read from fifo */
			return 0;
		}
	}
}

int flex_rx_4fsk_sync(ax_config* config, ax_packet* rx_pkt, wsfTimer_t* timer,
					  unsigned expected_rx_bytes)
{
	ax_rx_chunk rx_chunk;
	uint16_t pkt_wr_index = 0;
	uint16_t length;

	// TODO: we can't return early from this function because of this behavior right here - we
	// leave, waiting on more packets, come back, and reset our to_discard bytes.
	unsigned to_discard = expected_rx_bytes;
	unsigned offset = 0;
	expected_rx_bytes = 40; // From AX Semi Example

	while(1)
	{
		/* Check if FIFO is not empty */
		if(ax_fifo_rx_softbits(config, &rx_chunk))
		{
			WsfTimerStop(timer); // TODO: Refactor so this is only called once per transfer

			/* Got something from FIFO */
			switch(rx_chunk.chunk_t)
			{
				case AX_FIFO_CHUNK_DATA:
					// 4FSK Sync example from AX Semi discards expected_rx_bytes before syncing...

					length = rx_chunk.chunk.data.length;
					if(to_discard)
					{
						// we're just flushing these bytes
						if(to_discard < length)
						{
							offset = to_discard;
							to_discard = 0;
						}
						else
						{
							to_discard -= length;
							continue;
						}
					}

					/* copy in this chunk */
					memcpy(rx_pkt->data + pkt_wr_index, rx_chunk.chunk.data.data + offset,
						   length - offset);
					pkt_wr_index += length;
					offset = 0;

					if(pkt_wr_index >= expected_rx_bytes)
					{
						// Then mark as done so we go to processing step
						// Note that we don't want to lose any overflow from our expected at this
						// stage!
						rx_pkt->length = pkt_wr_index;
						return 1;
					}
				default:
					break;
			}
		}
	}

	// TODO: add a timeout. Should be like 25+ms
}

int flex_rx_4fsk(ax_config* config, flex_payload_t* flex_payload, ax_packet* rx_pkt,
				 wsfTimer_t* timer, unsigned expected_rx_bytes)
{
	ax_rx_chunk rx_chunk;

	// TODO: we can't return early from this function because of this behavior right here - we
	// leave, waiting on more packets, come back, and reset our to_discard bytes.
	uint16_t pkt_wr_index =
		rx_pkt->length; // Remember, we stored some data during the sync process!
	uint16_t length;
	uint16_t bytes_processed;
	uint8_t rx_data_offset = 0;

	while(1)
		if(ax_fifo_rx_softbits(config, &rx_chunk))
		{
			WsfTimerStop(timer); // TODO: Refactor so this is only called once per transfer

			/* Got something from FIFO */
			switch(rx_chunk.chunk_t)
			{
				case AX_FIFO_CHUNK_DATA:
					length = rx_chunk.chunk.data.length;

					// Now we can process the packet data :)
					bytes_processed =
						handle_4fsk_rx(flex_payload, rx_pkt->data + pkt_wr_index,
									   expected_rx_bytes - pkt_wr_index, // remaining bytes
									   rx_chunk.chunk.data.data + rx_data_offset, length);

					// Reset data pointer offset
					rx_data_offset = 0;

					// Update our rx buffer index with the processed bytes from the 4fsk handler
					pkt_wr_index += bytes_processed;

					/* are we done for this packet */
					if(pkt_wr_index >= expected_rx_bytes)
					{
						rx_pkt->length = expected_rx_bytes;
						return 1;
					}
					break;
				default:
					break;
			}
		}

	// TODO: add a timeout. Should be 100+ms
}

/******************
 * Implementations *
 ******************/

void flex_radio_init(flex_radio_t radio)
{
	switch(radio)
	{
		case RADIO_929MHZ:
			radio0_init();
			break;
		case RADIO_152_6_MHZ:
			radio1_init();
			break;
		default:
			assert(0);
	};
};

void flex_radio_off(flex_radio_t radio)
{
	switch(radio)
	{
		case RADIO_929MHZ:
			ax_off(&radio0_config);
			break;
		case RADIO_152_6_MHZ:
			ax_off(&radio1_config);
			break;
		default:
			assert(0 && "Invalid Radio");
	};
}

int radio0_rx()
{
	while(flex_rx(&radio0_config, &radio0_flex_payload, &radio0_rx_packet, &radio0_timer_,
				  radio0_expected_rx_bytes, radio0_flex_state))
	{
#ifdef DEBUG_PACKETS
		print_packet(RADIO_929MHZ, &radio0_rx_packet);
#endif
		radio0_flex_state = interpret_message(radio0_flex_state, &radio0_flex_payload,
											  radio0_rx_packet.data, radio0_rx_packet.length);
		radio0_flex_state = radio_react(&radio0_config, radio0_flex_state, &radio0_rx_packet,
										&radio0_expected_rx_bytes);
	}

	return 0;
}

int radio1_rx()
{
	while(flex_rx(&radio1_config, &radio0_flex_payload, &radio1_rx_packet, &radio1_timer_,
				  radio1_expected_rx_bytes, radio1_flex_state))
	{
#ifdef DEBUG_PACKETS
		print_packet(RADIO_929MHZ, &radio1_rx_packet);
#endif
		radio1_flex_state = interpret_message(radio1_flex_state, &radio1_flex_payload,
											  radio1_rx_packet.data, radio1_rx_packet.length);
		radio1_flex_state = radio_react(&radio1_config, radio1_flex_state, &radio1_rx_packet,
										&radio1_expected_rx_bytes);
	}

	return 0;
}

void flex_register_timestamp_function(timestamp_func_t func)
{
	flex_decoder_register_timestamp_function(func);
}

void flex_register_enqueue_func(enqueue_func_t func)
{
	flex_decoder_register_enqueue_func(func);
}

void flex_register_addr_filter_func(addr_filter_func_t func)
{
	flex_decoder_register_addr_filter_func(func);
}
