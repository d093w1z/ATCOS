#pragma once
#include <string>

// Blocking HTTPS GET; returns the body or throws std::runtime_error (network error, HTTP
// status >= 400, or a build without libcurl). Safe to call from a worker thread.
std::string HttpGet(const std::string& url);
