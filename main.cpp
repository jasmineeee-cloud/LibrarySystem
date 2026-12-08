#include <QApplication>
#include <QPointer>
#include "loginwindow.h"
#include "mainwindow.h"
#include "theme.h"
#include "revisionui.h"
#include <cstdio>
#include "applog.h"

int main(int argc,char *argv[]){
    QApplication app(argc,argv);
    app.setApplicationName("LibrarySystem");
    app.setApplicationVersion("1.12.0");
    AppLog::initialize();
    qRegisterMetaType<Session>();
    applyTheme(app);
    if(app.arguments().contains("--self-check")){
        bool valid=false;{auto probe=QSqlDatabase::addDatabase("QODBC","runtime-check");valid=probe.isValid();}
        QSqlDatabase::removeDatabase("runtime-check");
        printf("Qt runtime OK; QODBC plugin load: %s\n",valid?"OK":"FAILED");return valid?0:2;
    }
    installInlineHelp(&app);
    LoginWindow login;
    QPointer<MainWindow> portal;
    QObject::connect(&login,&LoginWindow::authenticated,&login,[&](const Session &session){
        portal=new MainWindow(session);
        portal->setAttribute(Qt::WA_DeleteOnClose);
        QObject::connect(portal,&MainWindow::logoutRequested,&login,[&](){
            login.reset();login.show();
            if(portal)portal->close();
        });
        portal->show();login.hide();
    });
    login.show();
    return app.exec();
}
