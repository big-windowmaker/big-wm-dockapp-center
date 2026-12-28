# SPDX-License-Identifier: GPL-2.0-or-later
project('big-wm-dockapp-center', 'c',
  version: '0.2.0',
  license: 'GPL-2.0-or-later',
  meson_version: '>= 1.0',
  default_options: ['c_std=gnu17', 'warning_level=2', 'buildtype=debugoptimized', 'b_ndebug=if-release'])

cc = meson.get_compiler('c')
prefix = get_option('prefix')
pkgdatadir = prefix / get_option('datadir') / meson.project_name()
libexecdir = prefix / 'lib' / meson.project_name()
# The session's scripts read the catalog too: it has a package of its own.
catalogdir = prefix / get_option('datadir') / 'big-wm-dockapps'

add_project_arguments(
  '-DG_LOG_DOMAIN="big-wm-dockapp-center"',
  '-DGETTEXT_PACKAGE="big-wm-dockapp-center"',
  '-DVERSION="@0@"'.format(meson.project_version()),
  '-DLOCALEDIR="@0@"'.format(prefix / get_option('localedir')),
  '-DPREVIEW_INIT="@0@"'.format(libexecdir / 'preview-init'),
  '-DDEMO_DIR="@0@"'.format(pkgdatadir / 'demo'),
  '-DFETCH_PACKAGE="@0@"'.format(libexecdir / 'fetch-package'),
  '-DINSTALL_SOURCE="@0@"'.format(libexecdir / 'build' / 'dockapp-install'),
  '-DCATALOG_PATH="@0@"'.format(catalogdir / 'dockapps.ini'),
  '-DPICTURE_DIR="@0@"'.format(catalogdir / 'previews'),
  '-DDOCK_AUDIO="/usr/lib/big-wm/big-wm-dock-audio"',
  '-DGLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_80',
  cc.get_supported_arguments('-Wno-unused-parameter', '-Wno-missing-field-initializers', '-Wformat=2',
                             '-Werror=implicit-function-declaration'),
  language: 'c')

glib = dependency('glib-2.0', version: '>= 2.80')
gio = dependency('gio-unix-2.0')
cairo = dependency('cairo')
wayland_server = dependency('wayland-server', version: '>= 1.22')
xcb = dependency('xcb')

scanner = find_program(dependency('wayland-scanner', native: true).get_variable('wayland_scanner'))
wayland_protocols = dependency('wayland-protocols').get_variable('pkgdatadir')
server_protocols = []
foreach xml : [wayland_protocols / 'stable/xdg-shell/xdg-shell.xml',
               'protocols/wlmaker-icon-unstable-v1.xml',
               'protocols/ext-input-observation-v1.xml']
  server_protocols += custom_target(
    input: xml, output: '@BASENAME@-server-protocol.h',
    command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
  server_protocols += custom_target(
    input: xml, output: '@BASENAME@-protocol.c',
    command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
endforeach

dock_control = 'protocols/wlmaker-dock-control-unstable-v1.xml'
client_protocols = [
  custom_target(input: dock_control, output: '@BASENAME@-client-protocol.h',
    command: [scanner, 'client-header', '@INPUT@', '@OUTPUT@']),
  custom_target(input: dock_control, output: '@BASENAME@-protocol.c',
    command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])]

preview_lib = static_library('preview', 'src/preview.c', 'src/stage.c', 'src/files.c', server_protocols,
  dependencies: [glib, gio, cairo, wayland_server])
preview_dep = declare_dependency(link_with: preview_lib, include_directories: include_directories('src'),
  dependencies: [glib, gio, cairo])

executable('preview-init', 'src/preview-init.c', dependencies: [xcb, glib, cairo],
  install: true, install_dir: libexecdir)
install_subdir('data/build', install_dir: libexecdir, follow_symlinks: false)
install_data('src/fetch-package.sh', rename: 'fetch-package', install_dir: libexecdir, install_mode: 'rwxr-xr-x')
install_subdir('data/demo', install_dir: pkgdatadir)
executable('dockapp-snap', 'tools/dockapp-snap.c', dependencies: preview_dep)

gnome = import('gnome')
gtk = dependency('gtk+-3.0', version: '>= 3.24')
resources = gnome.compile_resources('dockapp-center', 'src/dockapp-center.gresource.xml', source_dir: 'src')
executable('big-wm-dockapp-center',
  'src/main.c', 'src/window.c', 'src/picker.c', 'src/details.c', 'src/local.c', 'src/pictures.c', 'src/fetch.c',
  'src/catalog.c', 'src/packages.c', 'src/source.c', 'src/store.c', 'src/session.c', 'src/session-x11.c', 'src/session-wayland.c',
  client_protocols, resources,
  dependencies: [preview_dep, gtk, dependency('atk', version: '>= 2.50'), dependency('cairo-gobject'), dependency('gtk+-x11-3.0'), dependency('gtk+-wayland-3.0'), dependency('x11'),
                 dependency('wayland-client')],
  install: true)

i18n = import('i18n')
catalog_keywords = []
foreach key : ['Name', 'Comment', 'Keywords', 'PreviewNote', 'WaylandReason', 'Option1Name', 'Option2Name']
  catalog_keywords += '--keyword=' + key
endforeach
subdir('po')
i18n.merge_file(input: 'data/io.github.big_windowmaker.DockappCenter.desktop.in',
  output: 'io.github.big_windowmaker.DockappCenter.desktop', type: 'desktop', po_dir: 'po',
  install: true, install_dir: get_option('datadir') / 'applications')
catalog = i18n.merge_file(input: 'catalog/dockapps.desktop.in', output: 'dockapps.ini', type: 'desktop', po_dir: 'po',
  args: catalog_keywords, install: true, install_dir: catalogdir)
sources = i18n.merge_file(input: 'catalog/sources.desktop.in', output: 'sources.ini', type: 'desktop', po_dir: 'po',
  args: catalog_keywords, install: true, install_dir: catalogdir)
install_subdir('catalog/previews', install_dir: catalogdir)

icons = get_option('datadir') / 'icons/hicolor'
foreach size : ['16x16', '32x32']
  install_data('data/big-wm-dockapp-center-small.svg', rename: 'big-wm-dockapp-center.svg',
    install_dir: icons / size / 'apps')
endforeach
install_data('data/big-wm-dockapp-center.svg', install_dir: icons / 'scalable/apps')

test('catalog',
  executable('test-catalog', 'tests/test-catalog.c', 'src/catalog.c', 'src/store.c',
    include_directories: 'src', dependencies: [glib, gio]),
  depends: sources,
  args: [catalog, meson.current_source_dir() / 'catalog/previews', meson.current_source_dir() / 'data/demo'])

test('session',
  executable('test-session', 'tests/test-session.c', 'src/session.c', 'src/picker.c', 'src/pictures.c',
    'src/catalog.c', 'src/store.c',
    include_directories: 'src', dependencies: [gtk]))

test('mnemonics', find_program('tests/check-mnemonics.py'),
  args: files('src/window.c', 'src/local.c', 'src/details.c', 'src/picker.c', 'po/es.po', 'po/pt_BR.po'))

test('install', find_program('tests/test-install.sh'), args: files('data/build/dockapp-install'))

xdg_shell = wayland_protocols / 'stable/xdg-shell/xdg-shell.xml'
test('stage',
  executable('test-stage', 'tests/test-stage.c',
    custom_target(input: xdg_shell, output: '@BASENAME@-client-protocol.h',
      command: [scanner, 'client-header', '@INPUT@', '@OUTPUT@']),
    dependencies: [preview_dep, dependency('wayland-client')]))
