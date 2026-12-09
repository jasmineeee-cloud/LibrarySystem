#pragma once
#include <QDialog>
#include <QFutureWatcher>
#include "../services/readerservice.h"
class QLineEdit;
class QComboBox;
class QDateEdit;
class QLabel;
class QPushButton;
class QCloseEvent;

class ReaderDialog : public QDialog {
  public:
    ReaderDialog(const Session &session, const ReaderRecord &record = {},
                 QWidget *parent = nullptr);
    bool isBusy() const {
        return m_busy;
    }
    QString savedNumber, savedMessage;
    void reject() override;

  protected:
    void closeEvent(QCloseEvent *event) override;

  private:
    void save();
    Session m_session;
    ReaderRecord m_record;
    QWidget *m_fields;
    QLineEdit *m_username, *m_password, *m_confirm, *m_number, *m_name, *m_department, *m_email;
    QComboBox *m_type;
    QDateEdit *m_until;
    QLabel *m_message;
    QPushButton *m_save, *m_cancel;
    QFutureWatcher<ReaderResult> *m_watcher;
    bool m_busy = false;
};
