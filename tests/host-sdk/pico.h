/* Minimal test shim for the Pico SDK's header-only PIO instruction encoders. */
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
typedef unsigned int uint;
#define PICO_PIO_VERSION 1
#define valid_params_if(group, expression) assert(expression)
#define PARAM_ASSERTIONS_ENABLED(group) 1
