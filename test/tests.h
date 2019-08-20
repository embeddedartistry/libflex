#ifndef TEST_H__
#define TEST_H__

// Cmocka needs these
// clang-format off
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <cmocka.h>
// clang-format on

int sync_tests(void);
int fsk2_1600_tests(void);
int fsk2_3200_tests(void);
int fsk4_1600_tests(void);
int fsk4_3200_tests(void);

#endif // TEST_H_
