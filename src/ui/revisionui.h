#pragma once
#include <QObject>
#include "../core/session.h"
#include "../services/revisionservice.h"
#include <functional>
class AsyncQuery;
class QWidget;
class QMainWindow;
class QListWidget;
class QTableWidget;
class QVBoxLayout;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QNetworkAccessManager;
class RevisionUi : public QObject {
  public:
    RevisionUi(QMainWindow *window, const Session &session, QListWidget *navigation,
               QTableWidget *table, QVBoxLayout *layout, QHBoxLayout *header,
               std::function<void()> refresh);
    bool isPage(const QString &key) const;
    void loadPage(const QString &key);
    void context(const QString &key);
    void afterLoad(const QString &key);
    bool advancedActive() const {
        return !m_filter.isEmpty();
    }
    static void help(QWidget *parent = nullptr);

  private:
    void display(const TableData &data);
    void edit(const QString &kind, bool create = false);
    void remove();
    void requestExternal();
    QMainWindow *m_window;
    Session m_session;
    QListWidget *m_nav;
    QTableWidget *m_table;
    QWidget *m_bar;
    QLabel *m_status;
    QPushButton *m_new, *m_edit, *m_remove, *m_extra, *m_selfBorrow, *m_selfReturn, *m_contact,
        *m_advanced, *m_clear, *m_remind, *m_lock, *m_publish, *m_read, *m_external;
    AsyncQuery *m_queries = nullptr;
    int m_generation = 0;
    QString m_key;
    QVariantMap m_filter;
    std::function<void()> m_refresh;
    QNetworkAccessManager *m_network;
};
void installInlineHelp(QObject *application);
