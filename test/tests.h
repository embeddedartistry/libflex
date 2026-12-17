#ifndef TEST_H__
#define TEST_H__

// Cmocka needs these
// clang-format off
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <cmocka.h>
// clang-format on

// State Machine Tests

int state_machine_sync_tests(void);
int state_machine_fsk2_1600_tests(void);
int state_machine_fsk2_3200_tests(void);
int state_machine_fsk4_3200_tests(void);
int state_machine_fsk4_6400_tests(void);

// Decoding Tests

int sync_tests(void);
int fsk2_1600_tests(void);
int fsk2_3200_tests(void);
int fsk4_3200_tests(void);
int fsk4_sync_tests(void);
int fsk4_variant_tests(void);
int fsk4_dc_tracking_tests(void);
int decode_address_tests(void);
int validation_tests(void);
int message_tests(void);

#endif // TEST_H_
