# SPDX-License-Identifier: GPL-2.0-or-later
project('big-wm-dockapp-center', 'c',
  version: '0.1.0',
  license: 'GPL-2.0-or-later',
  meson_version: '>= 1.0',
  default_options: ['c_std=gnu17', 'warning_level=2', 'buildtype=debugoptimized', 'b_ndebug=if-release'])

cc = meson.get_compiler('c')
prefix = get_option('prefix')
pkgdatadir = prefix / get_option('datadir') / meson.project_name()
libexecdir = prefix / 'lib' / meson.project_name()

add_project_arguments(
  '-DG_LOG_DOMAIN="big-wm-dockapp-center"',
  '-DGETTEXT_PACKAGE="big-wm-dockapp-center"',
  '-DVERSION="@0@"'.format(meson.project_version()),
  '-DLOCALEDIR="@0@"'.format(prefix / get_option('localedir')),
  '-DPREVIEW_INIT="@0@"'.format(libexecdir / 'preview-init'),
  '-DDEMO_DIR="@0@"'.format(pkgdatadir / 'demo'),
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

preview_lib = static_library('preview', 'src/preview.c', 'src/stage.c', server_protocols,
  dependencies: [glib, gio, cairo, wayland_server])
preview_dep = declare_dependency(link_with: preview_lib, include_directories: include_directories('src'),
  dependencies: [glib, gio, cairo])

executable('preview-init', 'src/preview-init.c', dependencies: [xcb, glib, cairo],
  install: true, install_dir: libexecdir)
snap = executable('dockapp-snap', 'tools/dockapp-snap.c', dependencies: preview_dep)
