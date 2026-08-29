#ifndef MUKETTEX_H
#define MUKETTEX_H

#include <stdbool.h>
#include <stdint.h>

#define MUKETTEX_VERSION_MAJOR 1
#define MUKETTEX_VERSION_MINOR 1
#define MUKETTEX_VERSION_PATCH 0

#define MUKETTEX_VERSION_NUMERIC 1.1.0

#define MUKETTEX_VERSION_STRING "1.1.0"

#define MUKETTEX_PLUGIN_NAME(name)	\
	mukx_plugctl ("Plugin:set_name(" ## name ## ")")

#endif

