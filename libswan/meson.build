swan_proto = custom_target(
  'swan_proto',
  input: ['proto/swan.capnp', capnpc_cpp_prog_native],
  output: ['swan.capnp.h', 'swan.capnp.c++'],
  command: [
    capnp_prog_native, 'compile', '-o@INPUT1@:@OUTDIR@',
    '--src-prefix=@CURRENT_SOURCE_DIR@/proto',
    '-I' + capnp_include_path,
    '@INPUT0@',
  ],
  install: true,
  install_dir: ['include/proto', false],
)
install_data(
  'proto/swan.capnp',
  install_dir: 'include/proto',
)

multiplayer_proto = custom_target(
  'multiplayer_proto',
  input: ['proto/multiplayer.capnp', capnpc_cpp_prog_native],
  output: ['multiplayer.capnp.h', 'multiplayer.capnp.c++'],
  command: [
    capnp_prog_native, 'compile', '-o@INPUT1@:@OUTDIR@',
    '--src-prefix=@CURRENT_SOURCE_DIR@/proto',
    '-I' + capnp_include_path,
    '@INPUT0@',
  ],
  install: true,
  install_dir: ['include/proto', false],
)

libswan_cflags = []
if has_ffmpeg
  libswan_cflags += '-DSWAN_FFMPEG_AVAILABLE'
endif

libswan = declare_dependency(
  sources: [swan_proto, multiplayer_proto],
  include_directories: ['include', '.'],
  dependencies: [
    common, libcygnet, libsdl, libcapnp,
  ] + maybe_libtracy,
  link_with: shared_library('swan',
    'src/inputmaps/axes.cc',
    'src/inputmaps/buttons.cc',
    'src/inputmaps/keys.cc',
    'src/inputmaps/mouse.cc',
    'src/systems/EntitySystem.cc',
    'src/systems/FluidSystem.cc',
    'src/systems/LightSystem.cc',
    'src/systems/TileSystem.cc',
    'src/traits/InventoryTrait.cc',
    'src/traits/PhysicsBodyTrait.cc',
    'src/Animation.cc',
    'src/assets.cc',
    'src/Chunk.cc',
    'src/Clock.cc',
    'src/Command.cc',
    'src/uiutil.cc',
    'src/EntityCollection.cc',
    'src/FrameRecorder.cc',
    'src/Game.cc',
    'src/GameServer.cc',
    'src/GameWindow.cc',
    'src/InputHandler.cc',
    'src/ItemStack.cc',
    'src/KeyValueStore.cc',
    'src/LightServer.cc',
    'src/Mod.cc',
    'src/MPClient.cc',
    'src/MPGame.cc',
    'src/MPServer.cc',
    'src/MPSocket.cc',
    'src/OS.cc',
    'src/rle.cc',
    'src/SoundPlayer.cc',
    'src/Tile.cc',
    'src/World.cc',
    'src/WorldData.cc',
    'src/WorldPlane.cc',
    swan_proto,
    multiplayer_proto,
    dependencies: [
      common, libcygnet, libthreads, libstb_image,
      libstb_vorbis, libcpptoml, libdl, libgl, libsdl,
      libimgui, libcapnp, libkj, libffmpeg,
      libsdl, libsdl_net,
    ] + maybe_libtracy,
    cpp_args: libswan_cflags,
    install: true,
    install_rpath: origin_rpath,
    include_directories: 'include/swan',
  ),
)
install_subdir(
  'include/swan',
  install_dir: 'include',
)

executable(
  'libswan_test',
  'test/lib/test.cc',
  'test/EntityCollectionImpl.t.cc',
  'test/ItemStack.t.cc',
  'test/KeyValueStore.t.cc',
  'test/rle.t.cc',
  'test/SlotAllocator.t.cc',
  swan_proto,
  dependencies: [libswan, libcapnp, libkj],
  include_directories: 'include/swan',
)
