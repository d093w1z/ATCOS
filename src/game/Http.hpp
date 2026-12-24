#pragma once
#include <string>

#include "core/feed.hpp"

// Blocking HTTPS request (GET, or POST of `form`); returns the body or throws
// std::runtime_error (network error, HTTP status >= 400 as "HTTP <code>", or a build
// without libcurl). Safe to call from a worker thread.
std::string HttpSend(const HttpRequest& request);
