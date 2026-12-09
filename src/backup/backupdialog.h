#pragma once
#include <QDialog>
#include "../core/session.h"
class BackupDialog : public QDialog {
  public:
    explicit BackupDialog(const Session &session, QWidget *parent = nullptr);
    void reject() override;

  private:
    bool m_busy = false;
};
