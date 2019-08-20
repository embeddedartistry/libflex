# Flex Decoder library build

flex_files = files(
	'csi.c',
	'dfe.c',
	'flex_decoder.c',
	#'flex_radio.c',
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
