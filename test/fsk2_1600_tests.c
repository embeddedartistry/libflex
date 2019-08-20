/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "tests.h"

static void fsk2_1600_test(void** state)
{
}

#pragma mark - Public Functions -

int fsk2_1600_tests(void)
{
	const struct CMUnitTest fsk2_1600_test_list[] = {
		cmocka_unit_test(fsk2_1600_test),
	};

	return cmocka_run_group_tests(fsk2_1600_test_list, NULL, NULL);
}
