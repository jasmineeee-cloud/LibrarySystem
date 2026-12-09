#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include "../core/authservice.h"
#include "../services/dataservice.h"
#include "../services/loanservice.h"
#include <cstdio>
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QFile input;
    input.open(stdin, QIODevice::ReadOnly);
    auto raw = input.read(16385);
    QJsonParseError error;
    auto document = QJsonDocument::fromJson(raw, &error);
    QJsonObject result;
    if (raw.size() > 16384 || error.error != QJsonParseError::NoError || !document.isObject())
        result = {{"success", false}, {"error", "invalid_json"}};
    else {
        auto request = document.object();
        auto action = request.value("action").toString();
        auto auth = AuthService::authenticate(request.value("username").toString(),
                                              request.value("password").toString());
        if (!auth.success || auth.session.isGuest())
            result = {{"success", false}, {"error", "authentication_failed"}};
        else if (action == "login")
            result = {{"success", true}, {"role", auth.session.role}};
        else if (action == "catalog") {
            auto table = DataService(auth.session)
                             .load("catalog", request.value("search").toString().left(200), false,
                                   false, {qMax(0, request.value("page").toInt()), 50});
            QJsonArray rows;
            for (const auto &row : table.rows) {
                QJsonArray cells;
                for (const auto &value : row)
                    cells.append(QJsonValue::fromVariant(value));
                rows.append(cells);
            }
            result = {{"success", table.success},
                      {"error", table.error},
                      {"headers", QJsonArray::fromStringList(table.headers)},
                      {"rows", rows},
                      {"total", table.totalRows}};
        } else if (action == "borrow") {
            auto loan =
                LoanService(auth.session).selfBorrow(request.value("catalog_no").toString());
            result = {{"success", loan.success},
                      {"message", loan.message},
                      {"id", QString::number(loan.id)}};
        } else
            result = {{"success", false}, {"error", "unknown_action"}};
    }
    auto output = QJsonDocument(result).toJson(QJsonDocument::Compact);
    fwrite(output.constData(), 1, output.size(), stdout);
    return 0;
}
