QT += widgets sql network concurrent
CONFIG += c++17
TEMPLATE = app
TARGET = LibrarySystem
SOURCES += main.cpp database.cpp authservice.cpp dataservice.cpp loginwindow.cpp mainwindow.cpp theme.cpp bookservice.cpp bookdialogs.cpp
HEADERS += database.h authservice.h dataservice.h session.h loginwindow.h mainwindow.h theme.h bookservice.h bookdialogs.h
FORMS += loginwindow.ui mainwindow.ui

SOURCES += readerservice.cpp readerdialog.cpp
HEADERS += readerservice.h readerdialog.h

SOURCES += loanservice.cpp loandialog.cpp
HEADERS += loanservice.h loandialog.h

SOURCES += circulationservice.cpp
HEADERS += circulationservice.h

SOURCES += dataservice_report.cpp

SOURCES += passwordservice.cpp categoryservice.cpp managementdialogs.cpp
HEADERS += categoryservice.h managementdialogs.h

SOURCES += schema_upgrade.cpp
HEADERS += schema_upgrade.h

SOURCES += revisionservice.cpp revisionqueries.cpp revisionui.cpp
HEADERS += revisionservice.h revisionui.h
