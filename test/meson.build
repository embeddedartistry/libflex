# Flex decoder test build definition

test_files = [
	'main.c',
	'decode_address.c',
	'sync_tests.c',
	'fsk2_1600_tests.c',
	'fsk2_3200_tests.c',
	'fsk4_1600_tests.c',
	'fsk4_3200_tests.c',
	'state_machine/sync_tests.c',
	'state_machine/fsk2_1600_tests.c',
	'state_machine/fsk2_3200_tests.c',
	'state_machine/fsk4_1600_tests.c',
	'state_machine/fsk4_3200_tests.c',
	'data/fsk2_1600.c',
	'data/fsk2_3200.c',
	'data/fsk_sync.c',
	'data/fsk4_demod.c',
	'data/fsk4_3200_raw_softbits.c',
]

libcmocka = meson.get_compiler('c', native: true).find_library('cmocka', required: false, disabler: true)

# Tests will only be compiled if libcmocka is found
flex_tests = executable('flex_test',
	test_files,
	c_args: ['-Wno-vla', '-Wno-unused-parameter'],
	include_directories: [
		include_directories('/usr/local/include/', is_system: true)
	],
	dependencies: [libcmocka, libflex_dep],
	native: true
)

#############################
# Register Tests with Meson #
#############################

test_output_dir = 'CMOCKA_XML_FILE=' + meson.build_root() + '/test/%g.xml'

test('flex_tests',
	flex_tests,
	env: [test_output_dir])
