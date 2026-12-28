#pragma once
#include <vector>
#include "pccheck.h"
#include "../shared/netcheck.h"
#include "../shared/steadywifi.h"

// The connection check: pings router and internet for about 10 seconds. Blocks, so call it on a thread.
std::vector<Finding> checkConnection(bool steadyWifiOn);

// The wording for given measurements (tested with made-up ones).
std::vector<Finding> connectionFindings(const Route& route, const WifiInfo& wifi, const PingStats& router, const PingStats& internet, bool steadyWifiOn);
