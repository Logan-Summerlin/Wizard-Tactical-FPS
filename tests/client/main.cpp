// grim_client_tests entry point: client-module tests that open no window.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "test_support.h"

namespace grim_test {
bool g_update_goldens = false;
}
