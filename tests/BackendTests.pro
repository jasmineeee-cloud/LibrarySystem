QT = core sql network concurrent
CONFIG += console c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = LibraryBackendTests
INCLUDEPATH += ..
SOURCES += backend.cpp ../src/services/dataservice.cpp ../src/core/audit.cpp ../src/core/database.cpp ../src/core/schema_upgrade.cpp ../src/core/connectionsettings.cpp ../src/core/applog.cpp ../src/core/authservice.cpp ../src/services/bookservice.cpp ../src/services/readerservice.cpp ../src/services/categoryservice.cpp ../src/services/revisionservice.cpp ../src/services/loanservice.cpp ../src/services/circulationservice.cpp ../src/backup/backupservice.cpp
HEADERS += ../src/core/asyncquery.h
RESOURCES += ../backup.qrc

SOURCES += ../src/recommendation/recommendationservice.cpp recommendationtests.cpp

SOURCES += ../src/analytics/demandservice.cpp demandtests.cpp

SOURCES += ../src/services/dashboardservice.cpp dashboardtests.cpp

SOURCES += ../src/ui/navigationgroups.cpp
HEADERS += ../src/ui/navigationgroups.h
SOURCES += navigationtests.cpp
SOURCES += reliabilitytests.cpp
include(../scripts/source_encoding.pri)
