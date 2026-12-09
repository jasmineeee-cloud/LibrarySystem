#include <QStringList>
#include "navigationgroups.h"
#include <QHash>
QVector<NavigationGroup> navigationGroups(const Session &s, const QVector<NavigationEntry> &items) {
    QVector<NavigationGroup> groups;
    QStringList labels = s.isAdmin()   ? QStringList{"馆藏管理", "借阅流通", "读者账号",
                                                     "统计决策", "消息公告", "系统维护"}
                         : s.isGuest() ? QStringList{"公开馆藏", "公告与帮助"}
                                       : QStringList{"借阅服务", "阅读与发现", "个人与消息"};
    for (const auto &label : labels)
        groups.push_back({label, {}});
    const QHash<QString, int> admin = {
        {"catalog", 0},       {"categories", 0},    {"sources", 0},      {"sources_manage", 0},
        {"loans", 1},         {"reservations", 1},  {"loanhistory", 1},  {"reservationhistory", 1},
        {"overdue", 1},       {"readers", 2},       {"reader_types", 2}, {"rules", 2},
        {"accounts", 2},      {"accounts_full", 2}, {"statistics", 3},   {"department", 3},
        {"announcements", 4}, {"messages", 4}};
    const QHash<QString, int> reader = {{"catalog", 0},       {"myloans", 0}, {"myreservations", 0},
                                        {"rules", 0},         {"sources", 1}, {"profile", 2},
                                        {"announcements", 2}, {"messages", 2}};
    const QHash<QString, int> guest = {
        {"catalog", 0}, {"rules", 0}, {"sources", 0}, {"announcements", 1}};
    const auto map = s.isAdmin() ? admin : s.isGuest() ? guest : reader;
    // Unknown future pages remain accessible in an explicit fallback category.
    for (const auto &item : items) {
        int index = map.value(item.key, -1);
        if (index < 0) {
            if (groups.last().title != "其他功能")
                groups.push_back({"其他功能", {}});
            index = groups.size() - 1;
        }
        auto entry = item;
        if (item.key == "accounts")
            entry.title = "账号概览";
        groups[index].entries.push_back(entry);
    }
    auto add = [&](int group, const QString &title, const QString &button) {
        groups[group].entries.push_back({title, "button:" + button});
    };
    if (s.isAdmin()) {
        add(3, "馆藏供需", "supplyDeskButton");
        add(3, "阅读推荐配置", "readingDiscoveryButton");
        add(5, "操作审计", "auditLogButton");
        add(5, "备份与恢复", "backupRestoreButton");
        add(5, "修改密码", "changePasswordButton");
        add(5, "操作帮助", "helpButton");
    } else if (!s.isGuest()) {
        add(1, "阅读发现", "readingDiscoveryButton");
        add(1, "预约助手", "supplyDeskButton");
        add(2, "修改密码", "changePasswordButton");
        add(2, "操作帮助", "helpButton");
    } else
        add(1, "操作帮助", "helpButton");
    return groups;
}
