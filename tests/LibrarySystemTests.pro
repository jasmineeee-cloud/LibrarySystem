QT += widgets sql network concurrent testlib
CONFIG += console c++17
TEMPLATE = app
TARGET = LibrarySystemTests
INCLUDEPATH += ..
SOURCES += main.cpp booktests.cpp ../database.cpp ../authservice.cpp ../dataservice.cpp ../loginwindow.cpp ../mainwindow.cpp ../theme.cpp ../bookservice.cpp ../bookdialogs.cpp
HEADERS += ../database.h ../authservice.h ../dataservice.h ../session.h ../loginwindow.h ../mainwindow.h ../theme.h ../bookservice.h ../bookdialogs.h
FORMS += ../loginwindow.ui ../mainwindow.ui

SOURCES += ../readerservice.cpp ../readerdialog.cpp
SOURCES += readertests.cpp
HEADERS += ../readerservice.h ../readerdialog.h

SOURCES += ../loanservice.cpp ../loandialog.cpp
HEADERS += ../loanservice.h ../loandialog.h

SOURCES += loantests.cpp
HEADERS += loantests.h

SOURCES += ../circulationservice.cpp
HEADERS += ../circulationservice.h

SOURCES += circulationtests.cpp
HEADERS += circulationtests.h

SOURCES += ../dataservice_report.cpp

SOURCES += reporttests.cpp
HEADERS += reporttests.h

SOURCES += ../passwordservice.cpp ../categoryservice.cpp ../managementdialogs.cpp
HEADERS += ../categoryservice.h ../managementdialogs.h

SOURCES += managementtests.cpp
HEADERS += managementtests.h

SOURCES += ../schema_upgrade.cpp
HEADERS += ../schema_upgrade.h

SOURCES += ../revisionservice.cpp ../revisionqueries.cpp ../revisionui.cpp
HEADERS += ../revisionservice.h ../revisionui.h

SOURCES += revisiontests.cpp
HEADERS += revisiontests.h

SOURCES += ../connectionsettings.cpp ../connectiondialog.cpp
HEADERS += ../connectionsettings.h ../connectiondialog.h

SOURCES += ../applog.cpp
HEADERS += ../applog.h

SOURCES += ../backupservice.cpp ../backupdialog.cpp
HEADERS += ../backupservice.h ../backupdialog.h
RESOURCES += ../backup.qrc
SOURCES += ../mainwindow_books.cpp ../mainwindow_readers.cpp ../mainwindow_loans.cpp ../mainwindow_management.cpp ../mainwindow_reports.cpp ../mainwindow_details.cpp

SOURCES += reliabilitytests.cpp
HEADERS += reliabilitytests.h

QT += printsupport
SOURCES += ../reportexport.cpp ../mainwindow_export.cpp
HEADERS += ../reportexport.h

SOURCES += exporttests.cpp
HEADERS += exporttests.h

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
