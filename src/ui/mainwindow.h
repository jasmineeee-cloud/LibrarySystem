#pragma once
#include <QMainWindow>
#include "../services/dataservice.h"
#include "../services/bookservice.h"
#include "../services/readerservice.h"
class QPushButton;
class QCheckBox;
class QLineEdit;
class QDateEdit;
class QComboBox;
class QLabel;
class RevisionUi;
class AsyncQuery;
class DashboardWidget;
class QStackedWidget;
namespace Ui {
class MainWindow;
}

class MainWindow : public QMainWindow {
    Q_OBJECT
  public:
    explicit MainWindow(const Session &session, QWidget *parent = nullptr);
    ~MainWindow();
  signals:
    void logoutRequested();

  private:
    void reload();
    void setupDashboard();
    void showHome();
    void dashboardAction(const QString &key);
    DashboardWidget *m_dashboard = nullptr;
    QStackedWidget *m_pages = nullptr;
    QPushButton *m_homeButton = nullptr;
    bool m_isHome = false;
    AsyncQuery *m_queries = nullptr;
    void showDetails();
    void exportReport();
    QPushButton *m_export = nullptr;
    QWidget *m_pager = nullptr;
    QPushButton *m_previous = nullptr, *m_next = nullptr;
    QComboBox *m_pageSize = nullptr;
    QLabel *m_pageLabel = nullptr;
    int m_pageIndex = 0;
    QString m_querySignature, m_tableResource, m_focusKey;
    void configureReports();
    void updateReportDates();
    ReportFilter reportFilter() const;
    bool selectedBook(BookRecord &book);
    void editBook(bool create);
    void manageCopies();
    void withdrawBook();
    void updateActions();
    bool selectedReader(ReaderRecord &reader);
    void editReader(bool create);
    void changeReaderState(bool paused);
    void closeReader();
    void borrowBook();
    void returnBook();
    void renewBook();
    void reserveBook();
    void cancelReservation();
    void pickupReservation();
    void changePassword();
    void editCategory(bool create);
    void deleteCategory();
    RevisionUi *m_revision = nullptr;
    Ui::MainWindow *ui;
    Session m_session;
    DataService m_data;
    BookService m_books;
    ReaderService m_readers;
    QWidget *m_categoryActions;
    QPushButton *m_categoryEdit, *m_categoryDelete;
    QWidget *m_reportPanel;
    QLineEdit *m_reportReader, *m_reportBook;
    QDateEdit *m_reportFrom, *m_reportTo;
    QCheckBox *m_reportDates;
    QComboBox *m_reportStatus, *m_statisticsKind;
    QLabel *m_reportReaderLabel, *m_reportBookLabel, *m_reportStatusLabel, *m_statisticsLabel;
    QWidget *m_renewActions, *m_reservationActions, *m_reserveActions;
    QPushButton *m_renew, *m_reserve, *m_cancelReservation, *m_pickup;
    QWidget *m_loanActions;
    QPushButton *m_return;
    QWidget *m_actions;
    QPushButton *m_edit, *m_copies, *m_withdraw;
    QCheckBox *m_archived;
    QWidget *m_readerActions;
    QPushButton *m_readerEdit, *m_readerPause, *m_readerResume, *m_readerClose;
    QCheckBox *m_closedReaders;
};
