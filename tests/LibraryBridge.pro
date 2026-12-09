QT = core sql network concurrent
CONFIG += console c++17
TEMPLATE = app
TARGET = LibraryBridge
SOURCES += ../src/server/bridge.cpp ../src/services/dataservice.cpp ../src/core/audit.cpp ../src/core/database.cpp ../src/core/schema_upgrade.cpp ../src/core/connectionsettings.cpp ../src/core/applog.cpp ../src/core/authservice.cpp ../src/services/bookservice.cpp ../src/services/readerservice.cpp ../src/services/categoryservice.cpp ../src/services/revisionservice.cpp ../src/services/loanservice.cpp ../src/services/circulationservice.cpp ../src/backup/backupservice.cpp
RESOURCES += ../backup.qrc
include(../scripts/source_encoding.pri)
