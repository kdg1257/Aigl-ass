/* Built-in UI sounds (host-testable). */
#pragma once
#include <stddef.h>
#include <stdint.h>
/* Returns malloc'd mono S16 PCM for "start","ok","error","shutter","boot", or NULL. */
int16_t *tone_gen_named(const char *name, uint32_t rate, size_t *out_samples);
