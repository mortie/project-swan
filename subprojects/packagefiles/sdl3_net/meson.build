project(
  'sdl3_net',
  'c',
  version: '3.2.0',
)

cc = meson.get_compiler('c')

sdl_dep = dependency('sdl3')

net_args = []

# BSDs aren't mentioned here because as long as HAVE_GETIFADDRS is defined,
# SDL3_net seems to auto-detect when <ifaddrs.h> defines PF_ROUTE
# and do things in the BSD way when that's the case.
if host_machine.system() == 'windows'
  add_project_arguments(
    '-DSDL_PLATFORM_WINDOWS',
    language: 'c',
  )
elif host_machine.system() == 'linux'
  add_project_arguments(
    '-DSDL_PLATFORM_LINUX',
    language: 'c',
  )
elif host_machine.system() == 'android'
  add_project_arguments(
    '-DSDL_PLATFORM_ANDROID',
    language: 'c',
  )
elif host_machine.system() == 'haiku'
  add_project_arguments(
    '-DSDL_PLATFORM_HAIKU',
    '-DHAVE_GETIFADDRS',
    language: 'c',
  )
endif

if host_machine.system() != 'haiku'
  if cc.has_function(
    'getifaddrs',
    prefix: '#include <ifaddrs.h>',
  )
    add_project_arguments(
      '-DHAVE_GETIFADDRS',
      language: 'c',
    )
  endif
endif

subdir('src')
net_lib = library(
  'sdl3_net',
  net_src,
  c_args: net_args,
  include_directories: 'include',
  dependencies: sdl_dep,
  install: true,
)

sdl3_net_dep = declare_dependency(
  include_directories: 'include',
  link_with: net_lib,
)
