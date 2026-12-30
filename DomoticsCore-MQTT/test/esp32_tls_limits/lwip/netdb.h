#pragma once

// Fake of lwIP's netdb.h, for esp32_fakes.h's suites: lwip_getaddrinfo() runs
// the lookup in lwIP's TCP/IP thread on a board, and never clears the cache.
// Here it writes the name down and answers esp32_fakes::kResolvedAddress.

#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <cstring>
#include <string>
#include "../esp32_fakes.h"

inline int lwip_getaddrinfo(const char* nodename, const char* servname,
                            const struct addrinfo* hints, struct addrinfo** res) {
    (void)servname;
    (void)hints;
    esp32_fakes::calls.trace += std::string("getaddrinfo(") + nodename + ") ";
    if (esp32_fakes::calls.coreLocked) ++esp32_fakes::calls.lockMisuses;  // would deadlock
    if (esp32_fakes::calls.dnsFails) return EAI_FAIL;
    static struct sockaddr_in addr;
    static struct addrinfo ai;
    memset(&addr, 0, sizeof(addr));
    memset(&ai, 0, sizeof(ai));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = esp32_fakes::kResolvedAddress;
    ai.ai_family = AF_INET;
    ai.ai_addr = reinterpret_cast<struct sockaddr*>(&addr);
    *res = &ai;
    return 0;
}

inline void lwip_freeaddrinfo(struct addrinfo*) {}
