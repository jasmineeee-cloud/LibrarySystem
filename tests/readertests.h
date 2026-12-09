#pragma once
#include "../src/core/session.h"
#include <functional>
void runReaderTests(const Session &admin, const Session &reader, const QString &images,
                    const std::function<void(const char *, bool)> &check);
