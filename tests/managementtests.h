#pragma once
#include "session.h"
#include <functional>
void runManagementTests(const Session &,const QString &,const std::function<void(const char *,bool)> &);
