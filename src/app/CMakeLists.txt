add_library(ksapp STATIC
  appcontext.h appcontext.cpp
  backupscheduler.h backupscheduler.cpp
  credits.h credits.cpp
  images.h images.cpp
  language.h language.cpp
  logging.h logging.cpp
  mainwindow.h mainwindow.cpp
  reasons.h reasons.cpp
  scanner.h scanner.cpp
  singleinstance.h singleinstance.cpp
  smoke.h smoke.cpp
  sound.h sound.cpp
  startup.h startup.cpp
  charts/barchart.h charts/barchart.cpp
  charts/methodbar.h charts/methodbar.cpp
  dialogs/cashmove.h dialogs/cashmove.cpp
  dialogs/category.h dialogs/category.cpp
  dialogs/confirm.h dialogs/confirm.cpp
  dialogs/correctdebt.h dialogs/correctdebt.cpp
  dialogs/customer.h dialogs/customer.cpp
  dialogs/discount.h dialogs/discount.cpp
  dialogs/exportas.h dialogs/exportas.cpp
  dialogs/google.h dialogs/google.cpp
  dialogs/held.h dialogs/held.cpp
  dialogs/importitems.h dialogs/importitems.cpp
  dialogs/installment.h dialogs/installment.cpp
  dialogs/openshift.h dialogs/openshift.cpp
  dialogs/ownerpin.h dialogs/ownerpin.cpp
  dialogs/pack.h dialogs/pack.cpp
  dialogs/person.h dialogs/person.cpp
  dialogs/pickcustomer.h dialogs/pickcustomer.cpp
  dialogs/pickdate.h dialogs/pickdate.cpp
  dialogs/quantity.h dialogs/quantity.cpp
  dialogs/restorebackup.h dialogs/restorebackup.cpp
  dialogs/returnsale.h dialogs/returnsale.cpp
  dialogs/shortcuts.h dialogs/shortcuts.cpp
  dialogs/unsaved.h dialogs/unsaved.cpp
  dialogs/voidsale.h dialogs/voidsale.cpp
  dialogs/zerostock.h dialogs/zerostock.cpp
  export/exportbutton.h export/exportbutton.cpp
  export/exporter.h export/exporter.cpp
  export/tablepages.h export/tablepages.cpp
  google/client.h google/client.cpp
  google/config.h google/config.cpp
  google/googlesheets.h google/googlesheets.cpp
  google/http.h google/http.cpp
  google/notes.h google/notes.cpp
  google/signin.h google/signin.cpp
  google/sheetwriter.h google/sheetwriter.cpp
  google/tokenstore.h google/tokenstore.cpp
  receipt/example.h receipt/example.cpp
  receipt/paperpainter.h receipt/paperpainter.cpp
  receipt/receiptpainter.h receipt/receiptpainter.cpp
  receipt/receiptprinter.h receipt/receiptprinter.cpp
  receipt/receiptview.h receipt/receiptview.cpp
  receipt/shiftslip.h receipt/shiftslip.cpp
  receipt/windowsprinting.h receipt/windowsprinting.cpp
  screens/cartpanel.h screens/cartpanel.cpp
  screens/cashier.h screens/cashier.cpp
  screens/debts.h screens/debts.cpp
  screens/history.h screens/history.cpp
  screens/itemform.h screens/itemform.cpp
  screens/items.h screens/items.cpp
  screens/login.h screens/login.cpp
  screens/paymentpanel.h screens/paymentpanel.cpp
  screens/rack.h screens/rack.cpp
  screens/reports.h screens/reports.cpp
  screens/settingsscreen.h screens/settingsscreen.cpp
  screens/setup.h screens/setup.cpp
  screens/shiftscreen.h screens/shiftscreen.cpp
  screens/stockscreen.h screens/stockscreen.cpp
  settings/aboutpage.h settings/aboutpage.cpp
  settings/backuppage.h settings/backuppage.cpp
  settings/cashierpage.h settings/cashierpage.cpp
  settings/googlepage.h settings/googlepage.cpp
  settings/languagepage.h settings/languagepage.cpp
  settings/page.h settings/page.cpp
  settings/peoplepage.h settings/peoplepage.cpp
  settings/receiptpage.h settings/receiptpage.cpp
  settings/shoppage.h settings/shoppage.cpp
  ui/busynotice.h ui/busynotice.cpp
  ui/controls.h ui/controls.cpp
  ui/dialog.h ui/dialog.cpp
  ui/emptystate.h ui/emptystate.cpp
  ui/enamelpanel.h ui/enamelpanel.cpp
  ui/flowlayout.h ui/flowlayout.cpp
  ui/focusring.h ui/focusring.cpp
  ui/imagepicker.h ui/imagepicker.cpp
  ui/pinpad.h ui/pinpad.cpp
  ui/rail.h ui/rail.cpp
  ui/recoverycode.h ui/recoverycode.cpp
  ui/screen.h
  ui/secondclick.h ui/secondclick.cpp
  ui/table.h ui/table.cpp
  ui/theme.h ui/theme.cpp
  ui/toast.h ui/toast.cpp
  ui/welcome.h ui/welcome.cpp
)
target_link_libraries(ksapp PUBLIC kscore Qt6::Widgets Qt6::Network Qt6::Svg Qt6::PrintSupport winmm winspool psapi crypt32)
target_compile_options(ksapp PRIVATE /WX)
target_precompile_headers(ksapp PRIVATE <QtWidgets/QtWidgets>)

# kunci dari Google Cloud, lihat docs/daftar-google.md. tanpa file ini menu Google tidak ada
set(KS_GOOGLE_ID "")
set(KS_GOOGLE_SECRET "")
set(google_client "${CMAKE_SOURCE_DIR}/google-client.json")
if(EXISTS "${google_client}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${google_client}")
  file(READ "${google_client}" google_json)
  string(JSON KS_GOOGLE_ID ERROR_VARIABLE google_error GET "${google_json}" installed client_id)
  if(google_error)
    message(FATAL_ERROR "google-client.json bukan kunci untuk Desktop app. Lihat docs/daftar-google.md.")
  endif()
  string(JSON KS_GOOGLE_SECRET ERROR_VARIABLE google_error GET "${google_json}" installed client_secret)
  if(google_error)
    set(KS_GOOGLE_SECRET "")
  endif()
  message(STATUS "Kunci Google: ada")
else()
  message(STATUS "Kunci Google: tidak ada, jadi tanpa Google Sheets")
endif()
configure_file(google/clientkey.h.in "${CMAKE_CURRENT_BINARY_DIR}/clientkey.h" @ONLY)
target_include_directories(ksapp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

file(GLOB KS_ASSETS "${CMAKE_SOURCE_DIR}/resources/fonts/*" "${CMAKE_SOURCE_DIR}/resources/ui/*"
  "${CMAKE_SOURCE_DIR}/resources/licenses/*")
qt_add_resources(ksapp ksapp_assets PREFIX / BASE "${CMAKE_SOURCE_DIR}/resources" FILES ${KS_ASSETS})

qt_add_translations(ksapp
  TS_FILES "${CMAKE_SOURCE_DIR}/i18n/kasirstok_en.ts"
  SOURCE_TARGETS ksapp kscore
  RESOURCE_PREFIX /i18n
  LUPDATE_OPTIONS -no-obsolete -locations none
)

configure_file(kasirstok.rc.in "${CMAKE_CURRENT_BINARY_DIR}/kasirstok.rc" @ONLY)
add_executable(KasirStok WIN32 main.cpp kasirstok.manifest "${CMAKE_CURRENT_BINARY_DIR}/kasirstok.rc")
target_link_libraries(KasirStok PRIVATE ksapp)
target_compile_definitions(KasirStok PRIVATE KS_VERSION="${PROJECT_VERSION}")
