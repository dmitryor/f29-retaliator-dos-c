// resource_stub.h: Lets a test say what the resources contain.

#ifndef RETAL_RESOURCE_STUB_H
#define RETAL_RESOURCE_STUB_H

#include <stdint.h>

#include "s_entity.h"

// Resource `first_selector` and those after it, `count` in all, contain
// `views`. All others load nothing, and a count of 0 means that none does.
void ResourceStubServe(const GeometryView *views, uint16_t first_selector,
                       uint8_t count);

#endif  // RETAL_RESOURCE_STUB_H
