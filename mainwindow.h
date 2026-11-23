#pragma once
#include <QMainWindow>
#include "dataservice.h"
#include "bookservice.h"
#include "readerservice.h"
class QPushButton;class QCheckBox;class QLineEdit;class QDateEdit;class QComboBox;class QLabel;
class RevisionUi;
namespace Ui { class MainWindow; }

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const Session &session,QWidget *parent=nullptr);
    ~MainWindow();
signals:
    void logoutRequested();
private:
    void reload();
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
    RevisionUi *m_revision=nullptr;
    Ui::MainWindow *ui;
    Session m_session;
    DataService m_data;
    BookService m_books;
    ReaderService m_readers;
    QWidget *m_categoryActions;
    QPushButton *m_categoryEdit,*m_categoryDelete;
    QWidget *m_reportPanel;
    QLineEdit *m_reportReader,*m_reportBook;
    QDateEdit *m_reportFrom,*m_reportTo;
    QCheckBox *m_reportDates;
    QComboBox *m_reportStatus,*m_statisticsKind;
    QLabel *m_reportReaderLabel,*m_reportBookLabel,*m_reportStatusLabel,*m_statisticsLabel;
    QWidget *m_renewActions,*m_reservationActions,*m_reserveActions;
    QPushButton *m_renew,*m_reserve,*m_cancelReservation,*m_pickup;
    QWidget *m_loanActions;
    QPushButton *m_return;
    QWidget *m_actions;
    QPushButton *m_edit,*m_copies,*m_withdraw;
    QCheckBox *m_archived;
    QWidget *m_readerActions;
    QPushButton *m_readerEdit,*m_readerPause,*m_readerResume,*m_readerClose;
    QCheckBox *m_closedReaders;
};
