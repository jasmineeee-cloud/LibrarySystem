QT = core sql network concurrent
CONFIG += console c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = LibraryBackendTests
INCLUDEPATH += ..
SOURCES += backend.cpp ../dataservice.cpp ../dataservice_report.cpp ../audit.cpp ../database.cpp ../schema_upgrade.cpp ../connectionsettings.cpp ../applog.cpp ../authservice.cpp ../passwordservice.cpp ../bookservice.cpp ../readerservice.cpp ../categoryservice.cpp ../revisionservice.cpp ../revisionqueries.cpp ../loanservice.cpp ../circulationservice.cpp ../backupservice.cpp
HEADERS += ../asyncquery.h
RESOURCES += ../backup.qrc

SOURCES += ../recommendationservice.cpp recommendationtests.cpp

SOURCES += ../demandservice.cpp demandtests.cpp

SOURCES += ../dashboardservice.cpp dashboardtests.cpp

SOURCES += ../navigationgroups.cpp
HEADERS += ../navigationgroups.h
SOURCES += navigationtests.cpp
include(../scripts/source_encoding.pri)
