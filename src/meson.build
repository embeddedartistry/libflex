# Flex Decoder library build

flex_files = files(
	'csi.c',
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
