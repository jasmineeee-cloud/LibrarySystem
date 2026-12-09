#pragma once
#include "../core/session.h"
#include <functional>
class QWidget;
namespace ReadingDiscovery {
void show(const Session &, QWidget *, std::function<void(const QString &)> openCatalog);
}
