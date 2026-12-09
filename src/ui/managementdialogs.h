#pragma once
#include <QDialog>
#include <QFutureWatcher>
#include "../core/authservice.h"
class QLineEdit;
class QPushButton;
class QLabel;
class QCloseEvent;
class PasswordDialog : public QDialog {
  public:
    explicit PasswordDialog(const Session &session, QWidget *parent = nullptr);
    bool isBusy() const {
        return m_busy;
    }
    void reject() override;

  protected:
    void closeEvent(QCloseEvent *event) override;

  private:
    QLineEdit *m_old, *m_new, *m_confirm;
    QPushButton *m_save, *m_cancel;
    QLabel *m_message;
    bool m_busy = false;
    QFutureWatcher<PasswordResult> *m_watcher;
};
class CategoryDialog : public QDialog {
  public:
    CategoryDialog(const Session &session, qint64 id = 0, const QString &name = {},
                   QWidget *parent = nullptr);
    qint64 savedId = 0;
    QString savedMessage;
};
