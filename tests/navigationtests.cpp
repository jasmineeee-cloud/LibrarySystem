#include "../src/ui/navigationgroups.h"
#include <QSet>
extern void check(bool, const char *);
void runNavigationTests() {
    Session admin;
    admin.role = "admin";
    Session reader;
    reader.role = "reader";
    Session guest;
    guest.role = "guest";
    QVector<NavigationEntry> items = {{"目录", "catalog"},
                                      {"借阅", "loans"},
                                      {"账号", "accounts_full"},
                                      {"统计", "statistics"},
                                      {"公告", "announcements"}};
    auto groups = navigationGroups(admin, items);
    check(groups.size() == 6, "administrator navigation has six categories");
    QSet<QString> keys;
    bool duplicate = false;
    for (const auto &g : groups)
        for (const auto &e : g.entries) {
            if (keys.contains(e.key))
                duplicate = true;
            keys.insert(e.key);
        }
    check(!duplicate, "navigation destinations are unique");
    for (const auto &e : items)
        check(keys.contains(e.key), "original administrator destination preserved");
    check(keys.contains("button:auditLogButton") && keys.contains("button:backupRestoreButton"),
          "maintenance services are grouped and reachable");
    auto readers = navigationGroups(
        reader, {{"馆藏", "catalog"}, {"我的预约", "myreservations"}, {"个人资料", "profile"}});
    check(readers.size() == 3, "reader navigation has three categories");
    QSet<QString> readerKeys;
    for (const auto &g : readers)
        for (const auto &e : g.entries)
            readerKeys.insert(e.key);
    check(readerKeys.contains("button:readingDiscoveryButton") &&
              readerKeys.contains("button:supplyDeskButton"),
          "reader discovery and reservation helper grouped together");
    check(!readerKeys.contains("button:auditLogButton"),
          "reader navigation does not add administrative maintenance");
    auto guests = navigationGroups(
        guest, {{"馆藏", "catalog"}, {"规则", "rules"}, {"公告", "announcements"}});
    check(guests.size() == 2, "guest navigation has two categories");
    bool privateAction = false;
    for (const auto &g : guests)
        for (const auto &e : g.entries)
            if (e.key.startsWith("button:") && e.key != "button:helpButton")
                privateAction = true;
    check(!privateAction, "guest gets no private service destinations");
    auto future = navigationGroups(admin, {{"新增功能", "future_page"}});
    check(future.last().title == "其他功能" && future.last().entries[0].key == "future_page",
          "unknown future pages remain accessible");
}
