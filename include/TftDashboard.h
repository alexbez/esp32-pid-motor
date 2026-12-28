#pragma once

#include "Dashboard.h"

// Linked only for TFT targets; all runtime TFT ownership stays in the worker task.
bool beginTftDashboard();
bool publishTftDashboard(const DashboardSnapshot& snapshot);
