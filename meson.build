project('xfce4-powerprofiles', 'c',
  version: '0.1.0',
  default_options: ['warning_level=2', 'c_std=c11'])

gtk = dependency('gtk+-3.0')
panel = dependency('libxfce4panel-2.0', version: '>= 4.18')

shared_module('powerprofiles',
  'src/plugin.c',
  'src/icon.c',
  dependencies: [gtk, panel],
  install: true,
  install_dir: get_option('libdir') / 'xfce4' / 'panel' / 'plugins')

install_data('powerprofiles.desktop',
  install_dir: get_option('datadir') / 'xfce4' / 'panel' / 'plugins')
