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

	overall_result |= state_machine_sync_tests();
	overall_result |= state_machine_fsk2_1600_tests();
	overall_result |= state_machine_fsk2_3200_tests();
	overall_result |= state_machine_fsk4_3200_tests();
	overall_result |= state_machine_fsk4_6400_tests();
	overall_result |= decode_address_tests();
	overall_result |= validation_tests();
	overall_result |= message_tests();
	overall_result |= sync_tests();
	overall_result |= fsk2_1600_tests();
	overall_result |= fsk2_3200_tests();
	overall_result |= fsk4_3200_tests();
	overall_result |= fsk4_sync_tests();
	overall_result |= fsk4_variant_tests();
	overall_result |= fsk4_dc_tracking_tests();

	return overall_result;
}
