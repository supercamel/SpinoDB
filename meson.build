project('spino-1.2', 'c', 'cpp', 'vala',
  version: '0.1.2',
  license: 'MIT',
  default_options: ['cpp_std=c++17',  'buildtype=release'],
)

gnome = import('gnome')
pkg = import('pkgconfig')

dependencies = [
  dependency('glib-2.0'),
  dependency('gobject-2.0')
  ]

spino_sources= [
  'cppsrc/query_executor.cpp',
  'cppsrc/query_parse.cpp',
  'cppsrc/database.cpp',
  'cppsrc/dom_node.cpp',
  'cppsrc/collection.cpp',
  'cppsrc/dom_arr.cpp',
  'cppsrc/dom_obj.cpp',
  'cppsrc/spino_squirrel.cpp',
  'spino_gobject/src/database.cpp',
  'spino_gobject/src/collection.cpp',
  'spino_gobject/src/cursor.cpp', 
  'spino_gobject/src/spino.cpp',
  'spino_gobject/src/document_viewer.cpp',
  'spino_gobject/src/document_node.cpp',
  'cppsrc/squirrel/squirrel/sqapi.cpp',
  'cppsrc/squirrel/squirrel/sqbaselib.cpp',
  'cppsrc/squirrel/squirrel/sqclass.cpp',
  'cppsrc/squirrel/squirrel/sqcompiler.cpp',
  'cppsrc/squirrel/squirrel/sqdebug.cpp',
  'cppsrc/squirrel/squirrel/sqfuncstate.cpp',
  'cppsrc/squirrel/squirrel/sqlexer.cpp',
  'cppsrc/squirrel/squirrel/sqmem.cpp',
  'cppsrc/squirrel/squirrel/sqobject.cpp',
  'cppsrc/squirrel/squirrel/sqstate.cpp',
  'cppsrc/squirrel/squirrel/sqtable.cpp',
  'cppsrc/squirrel/squirrel/sqvm.cpp',
  'cppsrc/squirrel/sqstdlib/sqstdaux.cpp',
  'cppsrc/squirrel/sqstdlib/sqstdblob.cpp',
  'cppsrc/squirrel/sqstdlib/sqstdmath.cpp',
  'cppsrc/squirrel/sqstdlib/sqstdrex.cpp',
  'cppsrc/squirrel/sqstdlib/sqstdstring.cpp',
  'cppsrc/squirrel/sqstdlib/sqstdstream.cpp',
  'cppsrc/squirrel/sqstdlib/sqstdio.cpp',
  'cppsrc/squirrel/sqstdlib/sqstdsystem.cpp'
  ]

spinolib= shared_library('spino-1.2',
  spino_sources,
  soversion: '2',
  cpp_args: ['-O3'],
  c_args: ['-O3'],
  vala_header: 'spino_gobject/inc/spino.h',
  vala_vapi: 'spino-1.2.vapi',
  vala_gir: 'spino-1.2.gir',
  include_directories : ['spino_gobject/inc', 'cppsrc/squirrel/include'],
  dependencies : dependencies,
  install : true
  )

pkg.generate(spinolib,
  subdirs: 'spino',
  version: '1.2',
  requires: ['gobject-2.0'],
  description: 'GObject bindings for SpinoDB'
  )

# Keep the historical pkg-config name usable by existing consumers.
pkg.generate(
  name: 'libspino',
  filebase: 'libspino',
  version: '1.2',
  description: 'Compatibility package for spino-1.2',
  requires: ['spino-1.2']
  )

headers = [
  'spino_gobject/inc/Spino-1.2.h',
  'spino_gobject/inc/spino_error.h',
  'spino_gobject/inc/database.h',
  'spino_gobject/inc/collection.h',
  'spino_gobject/inc/cursor.h',
  'spino_gobject/inc/document_viewer.h',
  'spino_gobject/inc/document_node.h'
  ]

install_headers(headers, subdir: 'spino')

introspection_sources = headers + [
  'spino_gobject/src/database.cpp',
  'spino_gobject/src/spino.cpp',
  'spino_gobject/src/collection.cpp',
  'spino_gobject/src/cursor.cpp',
  'spino_gobject/src/document_viewer.cpp',
  'spino_gobject/src/document_node.cpp'
  ]

spino_gir = gnome.generate_gir(spinolib,
  sources : introspection_sources,
  nsversion : '1.2',
  namespace : 'Spino',
  symbol_prefix : 'spino',
  identifier_prefix : 'Spino',
  export_packages : 'spino-1.2',
  header : 'Spino-1.2.h',
  includes : ['GObject-2.0'],
  install : true,
  install_dir_typelib: get_option('libdir') / 'girepository-1.0'
  )[0]

gnome.generate_vapi('spino-1.2',
  install: true,
  sources: spino_gir
  )

binding_tests = executable('gobject-tests',
  'tests/gobject/bindings.c',
  include_directories: include_directories('spino_gobject/inc'),
  dependencies: dependencies,
  link_with: spinolib,
  build_by_default: false
)
test('GObject bindings', binding_tests)
