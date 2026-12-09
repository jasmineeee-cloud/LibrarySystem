#include "bookdialogs.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QComboBox>
#include <QDateEdit>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QGroupBox>
#include <QMessageBox>

BookDialog::BookDialog(BookService &service, const BookRecord &book, QWidget *parent)
    : QDialog(parent), m_service(service), m_book(book) {
    setObjectName("BookDialog");
    setWindowTitle(book.id ? QString::fromUtf8("修改图书资料") : QString::fromUtf8("新增图书"));
    setMinimumWidth(570);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(26, 24, 26, 24);
    layout->setSpacing(14);
    auto *intro = new QLabel(
        book.id ? QString::fromUtf8("修改后点击保存。图书编号、书名、作者、出版社和分类为必填项。")
                : QString::fromUtf8("先登记一种图书，再通过“实体册管理”添加可借的实际册数。"));
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto *form = new QFormLayout;
    form->setSpacing(12);
    layout->addLayout(form);
    auto edit = [&](const char *name, int max, const QString &value) {
        auto *w = new QLineEdit(value);
        w->setObjectName(name);
        w->setMaxLength(max);
        return w;
    };
    m_code = edit("catalogNoEdit", 30, book.catalogNo);
    m_code->setPlaceholderText("BOOK-0011");
    form->addRow(QString::fromUtf8("图书编号 *"), m_code);
    m_title = edit("titleEdit", 150, book.title);
    form->addRow(QString::fromUtf8("书名 *"), m_title);
    m_author = edit("authorEdit", 100, book.author);
    form->addRow(QString::fromUtf8("作者 *"), m_author);
    m_publisher = edit("publisherEdit", 100, book.publisher);
    form->addRow(QString::fromUtf8("出版社 *"), m_publisher);
    m_category = new QComboBox;
    m_category->setObjectName("categoryCombo");
    m_category->addItem(QString::fromUtf8("请选择分类"), 0);
    form->addRow(QString::fromUtf8("分类 *"), m_category);
    m_hasDate = new QCheckBox(QString::fromUtf8("填写出版日期"));
    m_hasDate->setChecked(book.publicationDate.isValid());
    m_hasDate->setObjectName("hasDateCheck");
    m_date =
        new QDateEdit(book.publicationDate.isValid() ? book.publicationDate : QDate::currentDate());
    m_date->setObjectName("publicationDateEdit");
    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat("yyyy-MM-dd");
    m_date->setEnabled(m_hasDate->isChecked());
    auto *dateRow = new QHBoxLayout;
    dateRow->addWidget(m_hasDate);
    dateRow->addWidget(m_date);
    form->addRow(QString::fromUtf8("出版日期"), dateRow);
    connect(m_hasDate, &QCheckBox::toggled, m_date, &QDateEdit::setEnabled);
    m_keywords = edit("keywordsEdit", 255, book.keywords);
    form->addRow(QString::fromUtf8("关键词"), m_keywords);
    m_error = new QLabel;
    m_error->setObjectName("bookErrorLabel");
    m_error->setWordWrap(true);
    m_error->setStyleSheet("color:#a33c32;");
    m_error->setMinimumHeight(42);
    layout->addWidget(m_error);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton(QString::fromUtf8("取消"));
    cancel->setObjectName("cancelBookButton");
    auto *save = new QPushButton(QString::fromUtf8("保存图书"));
    save->setObjectName("saveBookButton");
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, [this]() { this->save(); });
    QVector<QPair<int, QString>> rows;
    QString error;
    if (!m_service.categories(rows, error)) {
        m_error->setText(error);
        save->setEnabled(false);
    } else
        for (const auto &row : rows)
            m_category->addItem(row.second, row.first);
    m_category->setCurrentIndex(qMax(0, m_category->findData(book.categoryId)));
    auto preview = [this]() {
        for (auto *field : {m_code, m_title, m_author, m_publisher})
            if (field->text().trimmed().isEmpty()) {
                m_error->setText("图书编号、书名、作者和出版社为必填项。");
                return;
            }
        if (m_category->currentData().toInt() <= 0) {
            m_error->setText("请选择图书分类。");
            return;
        }
        m_error->clear();
    };
    for (auto *field : {m_code, m_title, m_author, m_publisher})
        connect(field, &QLineEdit::textChanged, this, preview);
    connect(m_category, &QComboBox::currentIndexChanged, this, preview);
}
void BookDialog::save() {
    auto b = m_book;
    b.catalogNo = m_code->text();
    b.title = m_title->text();
    b.author = m_author->text();
    b.publisher = m_publisher->text();
    b.categoryId = m_category->currentData().toInt();
    b.keywords = m_keywords->text();
    b.publicationDate = m_hasDate->isChecked() ? m_date->date() : QDate();
    const auto result = m_service.saveBook(b);
    if (!result.success) {
        m_error->setText(result.message);
        return;
    }
    savedId = result.id;
    savedMessage = result.message;
    accept();
}
CopiesDialog::CopiesDialog(BookService &service, const BookRecord &book, QWidget *parent)
    : QDialog(parent), m_service(service), m_book(book) {
    setObjectName("CopiesDialog");
    setWindowTitle(QString::fromUtf8("实体册管理 · ") + book.title);
    resize(930, 710);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 22, 24, 22);
    layout->setSpacing(12);
    auto *title = new QLabel(QString::fromUtf8("%1  ·  %2").arg(book.catalogNo, book.title));
    title->setWordWrap(true);
    layout->addWidget(title);
    m_table = new QTableWidget;
    m_table->setObjectName("copiesTable");
    m_table->setColumnCount(6);
    m_table->setHorizontalHeaderLabels(
        {QString::fromUtf8("内部编号"), QString::fromUtf8("册条码"), QString::fromUtf8("书架位置"),
         QString::fromUtf8("状态"), QString::fromUtf8("入库日期"), QString::fromUtf8("借出情况")});
    m_table->setColumnHidden(0, true);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setStretchLastSection(true);
    layout->addWidget(m_table, 1);
    auto *group = new QGroupBox(QString::fromUtf8("登记新实体册"));
    auto *form = new QFormLayout(group);
    form->setSpacing(10);
    m_prefix = new QLineEdit(QString("CP-%1").arg(book.id));
    m_prefix->setObjectName("barcodePrefixEdit");
    m_prefix->setMaxLength(32);
    form->addRow(QString::fromUtf8("条码前缀"), m_prefix);
    m_first = new QSpinBox;
    m_first->setObjectName("firstNumberSpin");
    m_first->setRange(1, 999999);
    m_count = new QSpinBox;
    m_count->setObjectName("copyCountSpin");
    m_count->setRange(1, 100);
    auto *numbers = new QHBoxLayout;
    numbers->addWidget(new QLabel(QString::fromUtf8("起始序号")));
    numbers->addWidget(m_first);
    numbers->addWidget(new QLabel(QString::fromUtf8("本批册数")));
    numbers->addWidget(m_count);
    form->addRow(QString::fromUtf8("序号与数量"), numbers);
    m_shelf = new QLineEdit;
    m_shelf->setObjectName("shelfEdit");
    m_shelf->setMaxLength(50);
    m_shelf->setPlaceholderText("A-01-01");
    form->addRow(QString::fromUtf8("书架位置 *"), m_shelf);
    m_date = new QDateEdit(QDate::currentDate());
    m_date->setObjectName("acquiredDateEdit");
    m_date->setDisplayFormat("yyyy-MM-dd");
    m_date->setCalendarPopup(true);
    form->addRow(QString::fromUtf8("入库日期"), m_date);
    m_preview = new QLabel;
    m_preview->setWordWrap(true);
    form->addRow(QString::fromUtf8("条码预览"), m_preview);
    layout->addWidget(group);
    m_message = new QLabel;
    m_message->setObjectName("copiesMessageLabel");
    m_message->setWordWrap(true);
    m_message->setMinimumHeight(30);
    layout->addWidget(m_message);
    auto *buttons = new QHBoxLayout;
    m_withdraw = new QPushButton(QString::fromUtf8("注销选中册"));
    m_withdraw->setObjectName("withdrawCopyButton");
    buttons->addWidget(m_withdraw);
    buttons->addStretch();
    auto *close = new QPushButton(QString::fromUtf8("关闭"));
    close->setObjectName("closeCopiesButton");
    m_add = new QPushButton(QString::fromUtf8("登记入库"));
    m_add->setObjectName("addCopiesButton");
    buttons->addWidget(close);
    buttons->addWidget(m_add);
    layout->addLayout(buttons);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_add, &QPushButton::clicked, this, [this]() { add(); });
    connect(m_withdraw, &QPushButton::clicked, this, [this]() { withdraw(); });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() { updateButtons(); });
    connect(m_prefix, &QLineEdit::textChanged, this, [this]() { preview(); });
    connect(m_first, qOverload<int>(&QSpinBox::valueChanged), this, [this]() { preview(); });
    connect(m_count, qOverload<int>(&QSpinBox::valueChanged), this, [this]() { preview(); });
    refresh();
    preview();
}
void CopiesDialog::preview() {
    m_preview->setText(QString("%1-%2  …  %1-%3")
                           .arg(m_prefix->text().trimmed())
                           .arg(m_first->value(), 3, 10, QChar('0'))
                           .arg(m_first->value() + m_count->value() - 1, 3, 10, QChar('0')));
}
void CopiesDialog::refresh() {
    QVector<CopyRecord> rows;
    QString error;
    if (!m_service.copies(m_book.id, rows, error)) {
        m_table->setRowCount(0);
        m_message->setText(error);
        m_add->setEnabled(false);
        updateButtons();
        return;
    }
    m_table->setRowCount(0);
    int next = 1;
    const auto prefix = m_prefix->text().trimmed() + "-";
    for (const auto &c : rows) {
        const int r = m_table->rowCount();
        m_table->insertRow(r);
        const auto state = c.status == "withdrawn"     ? QString::fromUtf8("已注销")
                           : c.status == "maintenance" ? QString::fromUtf8("维修中")
                           : c.status == "lost"        ? QString::fromUtf8("遗失")
                                                       : QString::fromUtf8("正常流通");
        QStringList values = {QString::number(c.id),
                              c.barcode,
                              c.shelf,
                              state,
                              c.acquiredOn.toString("yyyy-MM-dd"),
                              c.borrowed ? QString::fromUtf8("借出中")
                                         : QString::fromUtf8("未借出")};
        for (int col = 0; col < values.size(); ++col)
            m_table->setItem(r, col, new QTableWidgetItem(values[col]));
        m_table->item(r, 0)->setData(Qt::UserRole, c.status);
        m_table->item(r, 0)->setData(Qt::UserRole + 1, c.borrowed);
        if (c.barcode.startsWith(prefix)) {
            bool ok = false;
            int n = c.barcode.mid(prefix.size()).toInt(&ok);
            if (ok)
                next = qMax(next, n + 1);
        }
    }
    m_first->setValue(qMin(next, 999999));
    m_table->resizeColumnsToContents();
    m_add->setEnabled(m_book.status == "active");
    updateButtons();
}
void CopiesDialog::updateButtons() {
    int r = m_table->currentRow();
    m_withdraw->setEnabled(m_book.status == "active" && r >= 0 && m_table->item(r, 0) &&
                           m_table->item(r, 0)->data(Qt::UserRole).toString() != "withdrawn" &&
                           !m_table->item(r, 0)->data(Qt::UserRole + 1).toBool());
}
void CopiesDialog::add() {
    const auto result = m_service.addCopies(m_book.id, m_prefix->text(), m_first->value(),
                                            m_count->value(), m_shelf->text(), m_date->date());
    m_message->setText(result.message);
    if (result.success)
        refresh();
}
void CopiesDialog::withdraw() {
    const int r = m_table->currentRow();
    if (r < 0)
        return;
    if (QMessageBox::question(this, QString::fromUtf8("确认注销"),
                              QString::fromUtf8("注销实体册 %1？该册将不再可借，历史记录会保留。")
                                  .arg(m_table->item(r, 1)->text())) != QMessageBox::Yes)
        return;
    const auto result = m_service.withdrawCopy(m_table->item(r, 0)->text().toLongLong());
    m_message->setText(result.message);
    if (result.success)
        refresh();
}
