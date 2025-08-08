#pragma once
#include "lwip/ip_addr.h"

void http_portal_start(ip4_addr_t ip);
void http_portal_stop(void);