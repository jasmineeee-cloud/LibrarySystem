#pragma once
#include "session.h"
#include <functional>
void runLoanTests(const Session &,const Session &,const QString &,const std::function<void(const char *,bool)> &);
