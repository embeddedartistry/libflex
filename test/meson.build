# Flex decoder test build definition

test_files = [
	'main.c',
	'decode_address.c',
	'validation_tests.c',
	'message_tests.c',
	'sync_tests.c',
	'fsk2_1600_tests.c',
	'fsk2_3200_tests.c',
	'fsk4_3200_tests.c',
	'fsk4_sync_tests.c',
	'fsk4_variant_tests.c',
	'fsk4_dc_tracking_tests.c',
	'state_machine/sync_tests.c',
	'state_machine/fsk2_1600_tests.c',
	'state_machine/fsk2_3200_tests.c',
	'state_machine/fsk4_3200_tests.c',
	'state_machine/fsk4_6400_tests.c',
	'data/fsk2_1600.c',
	'data/fsk2_3200.c',
	'data/fsk_sync.c',
	'data/fsk4_demod.c',
	'data/fsk4_3200_raw_softbits.c',
	'data/fsk4_3200_synthetic.c',
	'data/fsk4_3200_captured.c',
	'data/fsk4_variants/fsk4_3200_v01_min_amp_no_preamble.c',
	'data/fsk4_variants/fsk4_3200_v02_max_amp_neg_dc.c',
	'data/fsk4_variants/fsk4_3200_v03_odd_preamble_trailing.c',
	'data/fsk4_variants/fsk4_3200_v04_phase_b_clean.c',
	'data/fsk4_variants/fsk4_3200_v05_phase_b_long_preamble_odd_len.c',
	'data/fsk4_variants/fsk4_3200_v06_one_symbol_preamble.c',
	'data/fsk4_variants/fsk4_3200_v07_phase_b_neg_dc.c',
	'data/fsk4_variants/fsk4_3200_v08_max_amp_clean.c',
]


# Tests will only be compiled if libcmocka is found
flex_tests = executable('flex_test',
	test_files,
	c_args: ['-Wno-vla', '-Wno-unused-parameter'],
	include_directories: [
		include_directories('/usr/local/include/', is_system: true)
	],
	dependencies: [cmocka_native_dep, libflex_dep],
	native: true,
	build_by_default: meson.is_subproject() == false,
)

#############################
# Register Tests with Meson #
#############################

test_output_dir = 'CMOCKA_XML_FILE=' + meson.project_build_root() + '/test/%g.xml'

if meson.is_subproject() == false
	test('flex_tests',
		flex_tests,
		env: [
			'CMOCKA_MESSAGE_OUTPUT=XML',
			test_output_dir
		])

	run_target('flex-tests',
		command: [flex_tests]
	)

	run_target('flex-tests-xml',
		command: [
			cmocka_with_env_script,
			flex_tests,
			cmocka_test_output_dir
		],
	)
endif
