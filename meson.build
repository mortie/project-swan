project(
  'swan', 'c', 'cpp',
  version: 'alpha-2026-11-30.0',
  default_options: [
    'cpp_std=c++20',
    'libdir=lib',
    'bindir=bin',
    'warning_level=3',
  ],
  meson_version: '>=1.11.0',
)

cmake = import('cmake')

swan_version = get_option('swan_version')
if swan_version == ''
  swan_version_cmd = run_command(
    ['git', 'describe', '--tags', '--always', '--dirty'],
    capture: true,
    check: true,
  )
  swan_version = swan_version_cmd.stdout().strip() + '+git'
endif

shaderpp_prog = find_program('./scripts/shaderpp.py')

if host_machine.system() == 'darwin'
  origin_rpath = '@loader_path'
else
  origin_rpath = '$ORIGIN'
endif
bin_rpath = origin_rpath + '/../' + get_option('libdir')

add_project_arguments('-Wno-unused-parameter', language: 'cpp')
if meson.get_compiler('cpp').get_id() == 'clang'
  add_global_arguments('-Werror=reorder-init-list', language : 'cpp')
endif

is_headless = get_option('swan_headless')
if is_headless
  add_project_arguments('-DSWAN_HEADLESS', language: 'cpp')
endif

maybe_libtracy = []
if get_option('trace')
  tracy_proj = subproject('tracy')
  maybe_libtracy = [tracy_proj.get_variable('tracy_dep')]
  add_project_arguments('-DTRACY_ENABLE', language: 'cpp')
endif

libsdl = dependency('sdl3', required: false)
if not libsdl.found()
  libsdl_opts = cmake.subproject_options()
  libsdl_opts.add_cmake_defines({
    'SDL_AUDIO': true,
    'SDL_VIDEO': true,
    'SDL_JOYSTICK': true,
    'SDL_HAPTIC': false,
    'SDL_HIDAPI': false,
    'SDL_POWER': false,
    'SDL_SENSOR': false,
    'SDL_DIALOG': false,
    'SDL_TRAY': false,
    'SDL_X11_XSCRNSAVER': false,
  })
  libsdl_opts.set_override_option('warning_level', '0')
  libsdl_sub = cmake.subproject('SDL3', options: libsdl_opts)
  libsdl = libsdl_sub.dependency('SDL3-shared')
  meson.override_dependency('sdl3', libsdl)
endif

libsdl_net_sub = subproject(
  'sdl3_net',
  default_options: [
    'warning_level=0',
  ],
)
libsdl_net = libsdl_net_sub.get_variable('sdl3_net_dep')

if is_headless
  libffmpeg = []
  has_ffmpeg = false
else
  libffmpeg = [
    dependency('libavcodec', required: get_option('ffmpeg')),
    dependency('libavdevice', required: get_option('ffmpeg')),
    dependency('libavfilter', required: get_option('ffmpeg')),
    dependency('libavformat', required: get_option('ffmpeg')),
    dependency('libavutil', required: get_option('ffmpeg')),
    dependency('libswresample', required: get_option('ffmpeg')),
    dependency('libswscale', required: get_option('ffmpeg')),
  ]

  has_ffmpeg = true
  foreach lib: libffmpeg
    if not lib.found()
      has_ffmpeg = false
      break
    endif
  endforeach
endif

libcpptoml = subproject('cpptoml-ng').get_variable('cpptoml_dep')
libdw = dependency('libdw', required: false)

if host_machine.system() == 'windows'
  libdl = meson.get_compiler('cpp').find_library('mingw32')
else
  libdl = meson.get_compiler('cpp').find_library('dl')
endif

libthreads = dependency('threads')

# The game engine doesn't use scisa,
# but we want it available to mods
scisa_sub = subproject('scisa')
libscisasm = scisa_sub.get_variable('libscisasm')
libscisavm = scisa_sub.get_variable('libscisavm')

subdir('third-party')

if is_headless
  libgl = []
elif host_machine.system() == 'windows'
  libgl = libglad
else
  libgl = dependency('OpenGL')
endif

common = declare_dependency(
  include_directories: 'include',
)

subdir('libcygnet')
subdir('libswan')
subdir('launcher')
install_subdir(
  'include/swan',
  install_dir: 'include',
)

swanbuild_args = [
  '-DSWAN_CXX_PATH="' + get_option('swan_cxx_path') + '"'
]
if get_option('swan_cxx_is_clang')
  swanbuild_args += '-DSWAN_CXX_IS_CLANG=1'
else
  swanbuild_args += '-DSWAN_CXX_IS_CLANG=0'
endif
if get_option('swan_cxx_is_mingw')
  swanbuild_args += '-DSWAN_CXX_IS_MINGW=1'
else
  swanbuild_args += '-DSWAN_CXX_IS_MINGW=0'
endif
swanbuild_args += '-DSWAN_OPTIMIZATION_FLAG="-O' + get_option('optimization') + '"'

# This is needed to work around Meson + GNU linker weirdness:
# https://github.com/mesonbuild/meson/issues/6036
# It needs to be conditional because other linkers, such as LLD,
# do not have a --no-as-needed flag.
swan_early_link_args = []
if meson.get_compiler('cpp').get_linker_id() == 'ld.bfd'
  swan_early_link_args += '-Wl,--no-as-needed'
endif

swan_deps = [
  libswan, libcygnet, common, libimgui, libgl, libsdl, libbackwardcpp,
  libcpptoml, libsha1, libscisasm, libscisavm, libsdl, libsdl_net,
] + maybe_libtracy

executable(
  'swan',
  'src/swan-build/build.cc',
  'src/swan/main.cc',
  swan_proto,
  install: true,
  install_rpath: bin_rpath,
  dependencies: swan_deps,
  override_options: ['b_asneeded=false'],
  cpp_args: swanbuild_args + [
    '-DSWAN_VERSION="' + swan_version + '"',
  ],
  link_early_args: swan_early_link_args,
)

executable(
  'swan-build',
  'src/swan-build/main.cc',
  'src/swan-build/build.cc',
  install: true,
  install_rpath: bin_rpath,
  dependencies: [
    libcpptoml,
    libsha1,
    common,
    libsdl,
  ],
  cpp_args: swanbuild_args,
)

executable(
  'swan-scanner',
  'src/swan-scanner/main.cc',
  swan_proto,
  install: false,
  dependencies: swan_deps,
  override_options: ['b_asneeded=false'],
  cpp_args: swanbuild_args,
  link_early_args: swan_early_link_args,
)

install_subdir('assets', install_dir: '')
install_subdir(
  'core.mod',
  install_dir: '',
  exclude_directories: [
    '.swanbuild',
    '.cache',
    'assets-src',
  ],
  exclude_files: [
    'compile_commands.json',
  ],
)
