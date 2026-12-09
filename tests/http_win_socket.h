#pragma once

#include "../src/net/http_win_core.h"

#include <memory>

// Test-only plain-HTTP transport for the Windows HTTP policy. It lets the
// policy run against a local server on a Linux host, where WinHTTP does not
// exist. The Windows test uses the real WinHTTP transport instead.
std::unique_ptr<http::win::Transport> prism_test_socket_transport();
