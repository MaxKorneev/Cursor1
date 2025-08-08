#pragma once
#include "lwip/ip_addr.h"

void dns_server_start(ip4_addr_t ip);
void dns_server_stop(void);