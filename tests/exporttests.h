#pragma once
#include "session.h"
#include <functional>
void runExportTests(const Session &admin,const Session &reader,const QString &output,const std::function<void(const char*,bool)> &check);
