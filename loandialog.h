#pragma once
#include <QDialog>
#include "loanservice.h"
class LoanDialog:public QDialog {
public:
    explicit LoanDialog(const Session &session,QWidget *parent=nullptr,qint64 reservationId=0,const QString &readerNo={});
    QString savedMessage;
};
