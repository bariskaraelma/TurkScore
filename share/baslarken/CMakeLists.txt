# SPDX-License-Identifier: GPL-3.0-only
#
# TurkScore (Makam Nota): the Başlarken (Get started) cards on the Learn page
# (LearnPageModel::baslarkenLessons). Each folder is a section, each .mscx / .mscz in it a card,
# with an optional .txt of the same name for the card texts. The cards are made by
# makam/egitim/baslarken_uret.py.

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/
      DESTINATION ${Mscore_SHARE_NAME}${Mscore_INSTALL_NAME}baslarken
      FILES_MATCHING
      PATTERN "*.mscx"
      PATTERN "*.mscz"
      PATTERN "*.txt"
      PATTERN "CMakeLists.txt" EXCLUDE
      )
