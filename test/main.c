/*
 * Copyright © 2019 Embedded Artistry LLC.
 * License: MIT. See LICENSE file for details.
 */

#include <tests.h>

int main(void)
{
	int overall_result = 0;

	// Generate JUnit results
	// cmocka_set_message_output(CM_OUTPUT_XML);

	overall_result |= sync_tests();
	overall_result |= fsk2_1600_tests();
	overall_result |= fsk2_3200_tests();
	overall_result |= fsk4_1600_tests();
	overall_result |= fsk4_3200_tests();

	return overall_result;
}
