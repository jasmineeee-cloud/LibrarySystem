#pragma once
#include "../core/session.h"
#include <functional>
class QWidget;
namespace SupplyDesk {
void show(const Session &, QWidget *, const QString &initialCode,
          std::function<void(const QString &)> openCatalog);
}
