# Flex Decoder library build

flex_files = files(
	'bits.c',
	'csi.c',
	'dfe.c',
	'flex_decoder.c',
	'flex_decoder_blocks.c',
	'flex_decoder_fiw.c',
	'flex_decoder_biw.c',
	'flex_decoder_sync.c',
	'flex_decoder_validation.c',
	'flex_decoder_vectors.c',
	'flex_decoder_4fsk_convert.c',
	'flex_state_machine.c',
)

libflex = static_library(
	'flex',
    flex_files,
    include_directories: include_directories('../shim'),
    pic: true
)

libflex_dep = declare_dependency(
	include_directories: [
		include_directories('.'),
		include_directories('../shim')
	],
	link_with: libflex,
)
