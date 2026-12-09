#include "confirmed.h"
#include "exporttests.h"
#include "../src/analytics/reportexport.h"
#include "../src/services/dataservice.h"
#include <QFile>
#include <QDateTime>
#include <QDir>
#include "../src/ui/mainwindow.h"
#include <QApplication>
#include <QPushButton>
#include <QComboBox>
#include <QTimer>
#include <QDialog>
#include <QPrintPreviewDialog>
void runExportTests(const Session &admin, const Session &reader, const QString &output,
                    const std::function<void(const char *, bool)> &check) {
    QDir().mkpath(output);
    DataService service(admin), personal(reader);
    ReportFilter filters;
    const auto current = service.exportData("catalog", {}, false, false, filters, {0, 2});
    const auto all = service.exportData("catalog", {}, false, false, filters);
    check("export current page differs from all matching records",
          current.success && all.success && current.rows.size() == 2 && all.rows.size() > 2 &&
              current.totalRows == all.rows.size());
    auto matched = service.exportData("catalog", "Qt桌面", false, false, filters);
    check("export retains keyword filter", matched.success && matched.rows.size() == 1);
    check("reader cannot export reader directory",
          !personal.exportData("readers", {}, false, false, filters).success);
    check("reader cannot export administrator history",
          !personal.exportData("loanhistory", {}, false, false, filters).success);
    check("account export not supported",
          !service.exportData("accounts", {}, false, false, filters).success);
    auto my = personal.exportData("myloans", {}, false, false, filters);
    auto visible = personal.load("myloans");
    check("reader export matches own visible records", my.success && my.rows == visible.rows);
    Session guest;
    guest.role = "guest";
    DataService publicData(guest);
    check("guest exports only public catalogue",
          publicData.exportData("catalog", {}, false, false, filters).success &&
              !publicData.exportData("myloans", {}, false, false, filters).success);
    auto forged = reader;
    forged.role = "admin";
    check("forged role cannot export private records",
          !DataService(forged).exportData("readers", {}, false, false, filters).success);
    filters.from = QDate(2026, 12, 2);
    filters.to = QDate(2026, 12, 1);
    check("invalid date filter rejects export",
          !service.exportData("loanhistory", {}, false, false, filters).success);
    TableData example;
    example.success = true;
    example.headers = {"编号", "书名", "作者", "日期", "状态", "备注"};
    for (int i = 0; i < 36; ++i)
        example.rows.append({i + 1, QString("数据库基础，第%1册\"测试\"").arg(i + 1), "示例作者",
                             QDate(2026, 12, 1), "在借",
                             QString("中文备注与分页测试，长内容需要换行。").repeated(2)});
    example.rows[0][5] = " =1+1\n第二行,\"引号\"";
    example.rows[1][5] = QVariant();
    example.rows[2][5] = "<script>unsafe</script>";
    const auto csv = ReportExport::csv(example, "中文测试报表", "日期：2026-12-01", "全部记录");
    check("CSV escapes quotes commas and embedded newlines",
          csv.contains("\"\"测试\"\"") && csv.contains("第二行,\"\"引号\"\""));
    check("CSV neutralizes spreadsheet formula prefixes", csv.contains("' =1+1"));
    check("HTML escapes data rather than interpreting markup",
          ReportExport::html(example, "测试", "条件", "全部").contains("&lt;script&gt;") &&
              !ReportExport::html(example, "测试", "条件", "全部").contains("<script>"));
    {
        MainWindow window(admin);
        window.show();
        waitForFixtureTable(window);
        bool previewSeen = false;
        QTimer::singleShot(80, [&]() {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            auto *scope = dialog->findChild<QComboBox *>("exportScopeCombo");
            auto *format = dialog->findChild<QComboBox *>("exportFormatCombo");
            if (!scope || !format) {
                dialog->reject();
                return;
            }
            scope->setCurrentIndex(1);
            format->setCurrentIndex(2);
            QTimer::singleShot(200, [&]() {
                auto *preview =
                    qobject_cast<QPrintPreviewDialog *>(QApplication::activeModalWidget());
                if (preview) {
                    previewSeen = true;
                    preview->grab().save(output + "/print-preview.png");
                    preview->reject();
                }
            });
            for (auto *button : dialog->findChildren<QPushButton *>())
                if (button->text() == "继续") {
                    button->click();
                    break;
                }
        });
        window.findChild<QPushButton *>("exportReportButton")->click();
        check("GUI print preview opens and cancels without printing", previewSeen);
        window.close();
    }
    QString error;
    const auto path = output + "/sample-export.csv";
    check("Chinese CSV file saved", ReportExport::saveCsv(path, example, "中文测试报表",
                                                          "日期：2026-12-01", "全部记录", error));
    QFile file(path);
    file.open(QIODevice::ReadOnly);
    auto bytes = file.readAll();
    check("CSV uses UTF8 BOM and metadata", bytes.startsWith(QByteArray::fromHex("efbbbf")) &&
                                                QString::fromUtf8(bytes).contains("导出条数"));
    file.close();
    check("PDF multi-page Chinese sample generated",
          ReportExport::savePdf(output + "/sample-export.pdf", example, "图书馆借阅报表",
                                "日期：2026-12-01；演示数据，仅作导出验证。", "全部符合条件的记录",
                                error));
    check("invalid output directory handled",
          !ReportExport::saveCsv(output + "/missing-parent/report.csv", example, "测试", "条件",
                                 "全部", error));
    auto empty = example;
    empty.rows.clear();
    check("empty export does not create a file",
          !ReportExport::saveCsv(output + "/empty.csv", empty, "测试", "条件", "全部", error) &&
              !QFile::exists(output + "/empty.csv"));
    auto failure = example;
    failure.success = false;
    failure.error = "读取失败";
    check("failed query cannot export stale rows",
          !ReportExport::saveCsv(output + "/failed.csv", failure, "测试", "条件", "全部", error));
    auto large = example;
    while (large.rows.size() <= 5000)
        large.rows.append(example.rows[0]);
    check("formatter rejects oversized exports",
          !ReportExport::saveCsv(output + "/too-large.csv", large, "测试", "条件", "全部", error));
    check("wide catalogue PDF generated",
          ReportExport::savePdf(output + "/wide-export.pdf", all, "馆藏目录",
                                "普通检索；默认A3横向打印宽表。", "全部符合条件的记录", error));
}
