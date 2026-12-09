#pragma once
#include "../src/core/session.h"
#include <functional>
void runManagementTests(const Session &, const QString &,
                        const std::function<void(const char *, bool)> &);
