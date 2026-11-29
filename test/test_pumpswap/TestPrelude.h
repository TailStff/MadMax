#pragma once

#ifdef __cplusplus
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

// Load the native test double before project headers can resolve the ESP32
// ExecutionEnv, whose public header depends on Preferences and Arduino APIs.
#include "ExecutionEnv.h"
#endif
