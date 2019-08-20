/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "flex_decoder.h"
#include "tests.h"

static void fsk4_3200_test(void** state) {}

#pragma mark - Public Functions -

int fsk4_3200_tests(void)
{
	const struct CMUnitTest fsk4_3200_test_list[] = {
		cmocka_unit_test(fsk4_3200_test),
	};

	return cmocka_run_group_tests(fsk4_3200_test_list, NULL, NULL);
}
