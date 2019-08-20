/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include "tests.h"

static void sync_test(void** state)
{
}

#pragma mark - Public Functions -

int sync_tests(void)
{
	const struct CMUnitTest sync_test_list[] = {
		cmocka_unit_test(sync_test),
	};

	return cmocka_run_group_tests(sync_test_list, NULL, NULL);
}
