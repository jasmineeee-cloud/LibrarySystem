#pragma once
#include <QDialog>
#include "../services/bookservice.h"
class QLineEdit;
class QComboBox;
class QDateEdit;
class QCheckBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;

class BookDialog : public QDialog {
  public:
    BookDialog(BookService &service, const BookRecord &book = {}, QWidget *parent = nullptr);
    qint64 savedId = 0;
    QString savedMessage;

  private:
    void save();
    BookService &m_service;
    BookRecord m_book;
    QLineEdit *m_code, *m_title, *m_author, *m_publisher, *m_keywords;
    QComboBox *m_category;
    QDateEdit *m_date;
    QCheckBox *m_hasDate;
    QLabel *m_error;
};
class CopiesDialog : public QDialog {
  public:
    CopiesDialog(BookService &service, const BookRecord &book, QWidget *parent = nullptr);

  private:
    void refresh();
    void add();
    void withdraw();
    void preview();
    void updateButtons();
    BookService &m_service;
    BookRecord m_book;
    QTableWidget *m_table;
    QLineEdit *m_prefix, *m_shelf;
    QSpinBox *m_first, *m_count;
    QDateEdit *m_date;
    QLabel *m_message, *m_preview;
    QPushButton *m_add, *m_withdraw;
};
