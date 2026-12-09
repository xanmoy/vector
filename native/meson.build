project('vector-native', 'c', version: '0.1.0', default_options: ['c_std=c11', 'warning_level=2'])
gtk = dependency('gtk4', version: '>=4.10')
vte = dependency('vte-2.91-gtk4')
adw = dependency('libadwaita-1')
executable('vector', 'main.c', dependencies: [gtk, vte, adw], install: true)

install_data('dev.xanmoy.Vector.desktop', install_dir: get_option('datadir') / 'applications')
install_data('../assets/icon.png', rename: 'dev.xanmoy.Vector.png', install_dir: get_option('datadir') / 'icons/hicolor/512x512/apps')
