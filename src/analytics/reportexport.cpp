#include "reportexport.h"
#include <QDateTime>
#include <QTextDocument>
#include <QTextOption>
#include <QPrinter>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QFileInfo>
#include <QDir>

QString ReportExport::display(const QVariant &v) {
    if (v.isNull())
        return "—";
    if (v.metaType().id() == QMetaType::QDateTime)
        return v.toDateTime().toString("yyyy-MM-dd HH:mm:ss");
    if (v.metaType().id() == QMetaType::QDate)
        return v.toDate().toString("yyyy-MM-dd");
    return v.toString();
}
namespace {
QString field(QString value) {
    auto trimmed = value.trimmed();
    if (!trimmed.isEmpty() && QString("=+-@").contains(trimmed.front()))
        value.prepend('\'');
    value.replace('"', "\"\"");
    return "\"" + value + "\"";
}
bool valid(const TableData &data, QString &error) {
    if (!data.success) {
        error = data.error;
        return false;
    }
    if (data.rows.isEmpty()) {
        error = "没有符合条件的记录，未创建文件。";
        return false;
    }
    if (data.rows.size() > 5000 || data.headers.isEmpty()) {
        error = "报表超过上限或没有列定义。";
        return false;
    }
    for (const auto &row : data.rows)
        if (row.size() != data.headers.size()) {
            error = "报表列数不一致。";
            return false;
        }
    return true;
}
}
QString ReportExport::csv(const TableData &data, const QString &title, const QString &conditions,
                          const QString &scope) {
    QStringList lines;
    for (const auto &pair : QList<QPair<QString, QString>>{
             {"报表", title},
             {"筛选与口径", conditions},
             {"范围", scope},
             {"生成时间", QDateTime::currentDateTime().toString(Qt::ISODate)},
             {"导出条数", QString::number(data.rows.size())}})
        lines << field(pair.first) + "," + field(pair.second);
    lines << "";
    QStringList headers;
    for (const auto &h : data.headers)
        headers << field(h);
    lines << headers.join(',');
    for (const auto &row : data.rows) {
        QStringList fields;
        for (const auto &v : row)
            fields << field(display(v));
        lines << fields.join(',');
    }
    return lines.join("\r\n") + "\r\n";
}
QString ReportExport::html(const TableData &data, const QString &title, const QString &conditions,
                           const QString &scope) {
    QString output =
        "<html><head><meta charset='utf-8'></head><body><h2>" + title.toHtmlEscaped() + "</h2><p>" +
        conditions.toHtmlEscaped() + "</p><p>范围：" + scope.toHtmlEscaped() + "　导出条数：" +
        QString::number(data.rows.size()) + "　生成：" +
        QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") +
        "</p><table border='1' cellspacing='0' cellpadding='5' width='100%'><thead><tr>";
    const int width = qMax(1, 100 / qMax(1, int(data.headers.size())));
    for (const auto &h : data.headers)
        output += "<th width='" + QString::number(width) + "%'>" + h.toHtmlEscaped() + "</th>";
    output += "</tr></thead><tbody>";
    for (const auto &row : data.rows) {
        output += "<tr>";
        for (const auto &v : row)
            output += "<td>" + display(v).toHtmlEscaped().replace("\n", "<br>") + "</td>";
        output += "</tr>";
    }
    return output + "</tbody></table></body></html>";
}
bool ReportExport::saveCsv(const QString &path, const TableData &data, const QString &title,
                           const QString &conditions, const QString &scope, QString &error) {
    if (!valid(data, error))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = "无法写入文件，请检查文件占用、目录权限和磁盘空间。";
        return false;
    }
    const auto bytes = QByteArray::fromHex("efbbbf") + csv(data, title, conditions, scope).toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        error = "保存未完成，请检查磁盘与文件占用。";
        return false;
    }
    return true;
}
void ReportExport::print(QPrinter *printer, const TableData &data, const QString &title,
                         const QString &conditions, const QString &scope) {
    QTextDocument document;
    document.setDefaultFont(QFont("Microsoft YaHei", 9));
    auto option = document.defaultTextOption();
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    document.setDefaultTextOption(option);
    document.setHtml(html(data, title, conditions, scope));
    document.print(printer);
}
bool ReportExport::savePdf(const QString &path, const TableData &data, const QString &title,
                           const QString &conditions, const QString &scope, QString &error) {
    if (!valid(data, error))
        return false;
    QTemporaryFile temporary(QFileInfo(path).absolutePath() + "/.report-XXXXXX.pdf");
    if (!temporary.open()) {
        error = "无法创建PDF临时文件，请检查目录权限。";
        return false;
    }
    const auto temp = temporary.fileName();
    temporary.close();
    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(temp);
    printer.setPageSize(QPageSize(data.headers.size() > 8 ? QPageSize::A3 : QPageSize::A4));
    printer.setPageOrientation(QPageLayout::Landscape);
    print(&printer, data, title, conditions, scope);
    QFile input(temp);
    if (printer.printerState() == QPrinter::Error || !input.open(QIODevice::ReadOnly) ||
        !input.peek(4).startsWith("%PDF")) {
        error = "PDF生成失败，请检查磁盘和打印组件。";
        return false;
    }
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly)) {
        error = "无法保存PDF，请检查文件是否占用或没有目录权限。";
        return false;
    }
    const auto bytes = input.readAll();
    if (output.write(bytes) != bytes.size() || !output.commit()) {
        error = "PDF保存未完成。";
        return false;
    }
    return true;
}
