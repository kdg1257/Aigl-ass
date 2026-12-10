/* Captive-portal DNS answer builder (pure C, host-testable). */
#pragma once
#include <stddef.h>
#include <stdint.h>
/* Builds a reply answering every A question with ip (network order) into out.
 * Returns reply length, or 0 if the query should be ignored. */
size_t dns_build_reply(const uint8_t *q, size_t qlen, uint32_t ip_be, uint8_t *out, size_t outlen);
