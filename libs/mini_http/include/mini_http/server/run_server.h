#pragma once

#include "mini_http/server/config.h"

#include <cstdint>

namespace mini_http {

int run_server(const ServerConfig& config);
int run_server(std::uint16_t port);

} // namespace mini_http
