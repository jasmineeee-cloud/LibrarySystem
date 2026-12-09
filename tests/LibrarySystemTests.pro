QT += widgets sql network concurrent testlib
CONFIG += console c++17
TEMPLATE = app
TARGET = LibrarySystemTests
INCLUDEPATH += ..
SOURCES += main.cpp booktests.cpp ../src/core/database.cpp ../src/core/authservice.cpp ../src/services/dataservice.cpp ../src/ui/loginwindow.cpp ../src/ui/mainwindow.cpp ../src/ui/theme.cpp ../src/services/bookservice.cpp ../src/ui/bookdialogs.cpp
HEADERS += ../src/core/database.h ../src/core/authservice.h ../src/services/dataservice.h ../src/core/session.h ../src/ui/loginwindow.h ../src/ui/mainwindow.h ../src/ui/theme.h ../src/services/bookservice.h ../src/ui/bookdialogs.h
FORMS += ../src/ui/loginwindow.ui ../src/ui/mainwindow.ui

SOURCES += ../src/services/readerservice.cpp ../src/ui/readerdialog.cpp
SOURCES += readertests.cpp
HEADERS += ../src/services/readerservice.h ../src/ui/readerdialog.h

SOURCES += ../src/services/loanservice.cpp ../src/ui/loandialog.cpp
HEADERS += ../src/services/loanservice.h ../src/ui/loandialog.h

SOURCES += loantests.cpp
HEADERS += loantests.h

SOURCES += ../src/services/circulationservice.cpp
HEADERS += ../src/services/circulationservice.h

SOURCES += circulationtests.cpp
HEADERS += circulationtests.h


SOURCES += reporttests.cpp
HEADERS += reporttests.h

SOURCES += ../src/services/categoryservice.cpp ../src/ui/managementdialogs.cpp
HEADERS += ../src/services/categoryservice.h ../src/ui/managementdialogs.h

SOURCES += managementtests.cpp
HEADERS += managementtests.h

SOURCES += ../src/core/schema_upgrade.cpp
HEADERS += ../src/core/schema_upgrade.h

SOURCES += ../src/services/revisionservice.cpp ../src/ui/revisionui.cpp
HEADERS += ../src/services/revisionservice.h ../src/ui/revisionui.h

SOURCES += revisiontests.cpp
HEADERS += revisiontests.h

SOURCES += ../src/core/connectionsettings.cpp ../src/ui/connectiondialog.cpp
HEADERS += ../src/core/connectionsettings.h ../src/ui/connectiondialog.h

SOURCES += ../src/core/applog.cpp
HEADERS += ../src/core/applog.h

SOURCES += ../src/backup/backupservice.cpp ../src/backup/backupdialog.cpp
HEADERS += ../src/backup/backupservice.h ../src/backup/backupdialog.h
RESOURCES += ../backup.qrc
SOURCES += ../src/ui/mainwindow_actions.cpp ../src/ui/mainwindow_views.cpp

SOURCES += reliabilitytests.cpp
HEADERS += reliabilitytests.h

QT += printsupport
SOURCES += ../src/analytics/reportexport.cpp
HEADERS += ../src/analytics/reportexport.h

SOURCES += exporttests.cpp
HEADERS += exporttests.h

SOURCES += ../src/core/audit.cpp ../src/ui/auditui.cpp
HEADERS += ../src/core/audit.h ../src/ui/auditui.h ../src/core/asyncquery.h

SOURCES += ../src/recommendation/recommendationservice.cpp ../src/recommendation/readingdiscovery.cpp
HEADERS += ../src/recommendation/recommendationservice.h ../src/recommendation/readingdiscovery.h

SOURCES += ../src/analytics/demandservice.cpp ../src/analytics/demanddialog.cpp
HEADERS += ../src/analytics/demandservice.h ../src/analytics/demanddialog.h

SOURCES += ../src/services/dashboardservice.cpp ../src/ui/dashboardwidget.cpp ../src/ui/mainwindow_dashboard.cpp
HEADERS += ../src/services/dashboardservice.h ../src/ui/dashboardwidget.h

SOURCES += ../src/ui/navigationgroups.cpp
HEADERS += ../src/ui/navigationgroups.h
include(../scripts/source_encoding.pri)
