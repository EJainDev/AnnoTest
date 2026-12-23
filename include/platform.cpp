#include <charconv>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <thread>
#include <vector>

#include "annotest_platform.h"

#ifdef _WIN32
#include "runtime/windows.inc"
#else
#include "runtime/posix.inc"
#endif
