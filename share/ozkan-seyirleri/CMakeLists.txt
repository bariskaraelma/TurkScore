# SPDX-License-Identifier: GPL-3.0-only
#
# TurkScore (Makam Nota): the İsmail Hakkı Özkan seyirs of the Learn page
# (LearnPageModel::ozkanLessons). One card per .mscx,
# with a .txt of the same name for the card texts and the TDV link. Made from the
# transcriptions by python makam/egitim/ozkan_uret.py.

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/
      DESTINATION ${Mscore_SHARE_NAME}${Mscore_INSTALL_NAME}ozkan-seyirleri
      FILES_MATCHING
      PATTERN "*.mscx"
      PATTERN "*.mscz"
      PATTERN "*.txt"
      PATTERN "CMakeLists.txt" EXCLUDE
      )
