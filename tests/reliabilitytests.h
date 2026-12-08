#pragma once
#include "session.h"
#include <functional>
void runReliabilityTests(const Session &admin,const QString &output,const std::function<void(const char*,bool)> &check);
