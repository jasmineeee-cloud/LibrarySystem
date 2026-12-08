QT += testlib
CONFIG += console
QT += widgets sql network concurrent
CONFIG += c++17
TEMPLATE = app
TARGET = DashboardUiTests
VERSION = 1.12.0
SOURCES += ../backupservice.cpp ../backupdialog.cpp
HEADERS += ../backupservice.h ../backupdialog.h
RESOURCES += ../backup.qrc
SOURCES += ../applog.cpp
HEADERS += ../applog.h
SOURCES += ../connectionsettings.cpp ../connectiondialog.cpp
HEADERS += ../connectionsettings.h ../connectiondialog.h
SOURCES += dashboard_ui.cpp ../database.cpp ../authservice.cpp ../dataservice.cpp ../loginwindow.cpp ../mainwindow.cpp ../theme.cpp ../bookservice.cpp ../bookdialogs.cpp
HEADERS += ../database.h ../authservice.h ../dataservice.h ../session.h ../loginwindow.h ../mainwindow.h ../theme.h ../bookservice.h ../bookdialogs.h
FORMS += ../loginwindow.ui ../mainwindow.ui

SOURCES += ../readerservice.cpp ../readerdialog.cpp
HEADERS += ../readerservice.h ../readerdialog.h

SOURCES += ../loanservice.cpp ../loandialog.cpp
HEADERS += ../loanservice.h ../loandialog.h

SOURCES += ../circulationservice.cpp
HEADERS += ../circulationservice.h

SOURCES += ../dataservice_report.cpp

SOURCES += ../passwordservice.cpp ../categoryservice.cpp ../managementdialogs.cpp
HEADERS += ../categoryservice.h ../managementdialogs.h

SOURCES += ../schema_upgrade.cpp
HEADERS += ../schema_upgrade.h

SOURCES += ../revisionservice.cpp ../revisionqueries.cpp ../revisionui.cpp
HEADERS += ../revisionservice.h ../revisionui.h

SOURCES += ../mainwindow_books.cpp ../mainwindow_readers.cpp ../mainwindow_loans.cpp ../mainwindow_management.cpp ../mainwindow_reports.cpp ../mainwindow_details.cpp

QT += printsupport
SOURCES += ../reportexport.cpp ../mainwindow_export.cpp
HEADERS += ../reportexport.h

SOURCES += ../audit.cpp ../auditui.cpp
HEADERS += ../audit.h ../auditui.h ../asyncquery.h

SOURCES += ../recommendationservice.cpp ../readingdiscovery.cpp
HEADERS += ../recommendationservice.h ../readingdiscovery.h

SOURCES += ../demandservice.cpp ../demanddialog.cpp
HEADERS += ../demandservice.h ../demanddialog.h

SOURCES += ../dashboardservice.cpp ../dashboardwidget.cpp ../mainwindow_dashboard.cpp
HEADERS += ../dashboardservice.h ../dashboardwidget.h

SOURCES += ../navigationgroups.cpp
HEADERS += ../navigationgroups.h
include(../scripts/source_encoding.pri)
