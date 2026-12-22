# Translations of the texts of the Fcitx5 addon. After changing a text, update the files from the project root:
#   xgettext --from-code=UTF-8 -C --keyword=_ --no-location --package-name=fcitx5-punto \
#       -o po/fcitx5-punto.pot fcitx5/punto_addon.hpp
#   xgettext --from-code=UTF-8 -L Desktop --no-location --package-name=fcitx5-punto \
#       -j -o po/fcitx5-punto.pot fcitx5/punto.conf.in
#   msgmerge --update --backup=none po/ru.po po/fcitx5-punto.pot
fcitx5_install_translation(fcitx5-punto)
