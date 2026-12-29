// resource_stub.c: Stands in for resource.c, so that a test can load a scene
// without the game's files. The test says beforehand what each resource
// contains. A resource it did not name loads nothing, and leaves the memory it
// was meant for as it is.
#include "resource_stub.h"

#include "s_entity.h"
#include "resource.h"

static const GeometryView *g_views;
static uint16_t g_first_selector;
static uint8_t g_count;

void ResourceStubServe(const GeometryView *views, uint16_t first_selector,
                       uint8_t count) {
  g_views = views;
  g_first_selector = first_selector;
  g_count = count;
}

void GetResourceDescriptor(uint16_t selector, ResourceDescriptor *descriptor) {
  (void)selector;
  (void)descriptor;
}

void ReadResourceFromRetalFile(uint16_t selector, uint8_t __far *segment_base,
                               uint16_t load_offset, uint16_t *image_end) {
  const GeometryView *resource;
  uint16_t index;

  if (selector < g_first_selector ||
      selector >= (uint16_t)(g_first_selector + g_count)) {
    return;
  }
  resource = &g_views[selector - g_first_selector];
  for (index = 0; index < resource->length; ++index) {
    segment_base[load_offset + index] = resource->bytes[index];
  }
  *image_end = (uint16_t)(load_offset + resource->length);
}
