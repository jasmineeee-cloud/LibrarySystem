#pragma once
#include <QWidget>
#include <QFutureWatcher>
#include "../core/session.h"
namespace Ui {
class LoginWindow;
}

class LoginWindow : public QWidget {
    Q_OBJECT
  public:
    explicit LoginWindow(QWidget *parent = nullptr);
    ~LoginWindow();
    void reset();
    bool isBusy() const {
        return m_busy;
    }
  signals:
    void authenticated(const Session &session);

  private:
    void submit();
    Ui::LoginWindow *ui;
    QFutureWatcher<AuthResult> *m_watcher;
    bool m_busy = false;
};
