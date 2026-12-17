# Flex Decoder library build

flex_files = files(
	'bits.c',
	'flex_decoder.c',
	'flex_decoder_blocks.c',
	'flex_decoder_fiw.c',
	'flex_decoder_biw.c',
	'flex_decoder_sync.c',
	'flex_decoder_validation.c',
	'flex_decoder_vectors.c',
	'flex_4fsk_demod.c',
	'flex_state_machine.c',
)

libflex = static_library(
	'flex',
    flex_files,
    pic: true
)

libflex_dep = declare_dependency(
	include_directories: [
		include_directories('.'),
	],
	link_with: libflex,
)
