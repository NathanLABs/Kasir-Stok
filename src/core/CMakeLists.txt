add_library(kscore STATIC
  money.h money.cpp
  quantity.h quantity.cpp
  pricing.h pricing.cpp
  costing.h costing.cpp
  errors.h errors.cpp
  result.h
  actor.h
  clock.h clock.cpp
  database.h database.cpp
  settings.h settings.cpp
  audit.h audit.cpp
  crypto.h crypto.cpp
  auth.h auth.cpp
  catalog.h catalog.cpp
  stock.h stock.cpp
  sales.h sales.cpp
  drafts.h drafts.cpp
  paymethod.h paymethod.cpp
  shifts.h shifts.cpp
  customers.h customers.cpp
  returns.h returns.cpp
  reports.h reports.cpp
  sheet.h
  zipfile.h zipfile.cpp
  exportfile.h exportfile.cpp
  reporttables.h reporttables.cpp
  numbertext.h numbertext.cpp
  importfile.h importfile.cpp
  itemimport.h itemimport.cpp
  volumes.h volumes.cpp
  backup.h backup.cpp
)
qt_add_resources(kscore kscore_schema PREFIX /kscore FILES schema_v1.sql schema_v2.sql)
target_include_directories(kscore PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(kscore PUBLIC Qt6::Core Qt6::Sql PRIVATE bcrypt miniz)
target_compile_options(kscore PRIVATE /WX)
target_precompile_headers(kscore PRIVATE <QtCore/QtCore> <QtSql/QtSql>)
