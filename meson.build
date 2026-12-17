project('Flex Message Decoder',
	['c', 'cpp'],
	default_options : [
		# `build.*` options affect `native: true targets`
		# plain options affect `native: false` targets.
		'c_std=c99', 'build.c_std=c99',
	],
	license: 'MIT',
	meson_version: '>=1.1.0',
	version: '0.9')

########################
# Identify Compiler(s) #
########################

# Pick up our common compiler variables + desired_*_flags variables
subdir('meson/compiler')
subdir('meson/compiler/c')

# Process the compilation flags
subdir('meson/compiler/check-and-apply-flags')

#########################
# Process Build Options #
#########################

if get_option('enable-werror') == true
	add_project_arguments('-Werror', language : ['c', 'cpp'])
endif

if get_option('enable-pedantic-error') == true
	add_project_arguments('-pedantic-errors', language : ['c', 'cpp'])
endif

#################
# Build Modules #
#################

subdir('meson/test/cmocka')

#######################
# Process source tree #
#######################

# Library build definition
subdir('src/')

# Test build definition
subdir('test/')

############################
# Supporting Build Targets #
############################

# We only need to run these tools if we are the primary project.
# This reduces config time and target clutting when in subproject mode.
if meson.is_subproject() == false
	subdir('meson/analysis/clang-tidy')
	subdir('meson/analysis/complexity')
	subdir('meson/analysis/cppcheck')
	subdir('meson/format')
	subdir('meson/docs/doxygen')
endif
