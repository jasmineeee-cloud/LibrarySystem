#pragma once
#include "session.h"
#include <functional>
void runRevisionTests(const Session &,const QString &,const std::function<void(const char *,bool)> &);
