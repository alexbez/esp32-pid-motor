#pragma once

#include "Dashboard.h"

// Only linked for MOTOR_TDISPLAY_S3; all TFT ownership stays in the worker task.
bool beginTDisplayDashboard();
bool publishTDisplayDashboard(const DashboardSnapshot& snapshot);
