// scene_fixture.c: Memory and model data for tests that need a scene. See
// scene_fixture.h.

#include "scene_fixture.h"

#include <dos.h>
#include <malloc.h>
#include <string.h>

#include "m_segments.h"
#include "resource_stub.h"
#include "s_entity.h"
#include "s_objects.h"
#include "s_local.h"

enum {
  // The size of both regions. The game's own are 64 KiB.
  kFixtureRegionBytes = 0xf010
};

uint8_t SceneFixtureAllocate(SceneFixture *fixture) {
  memset(fixture, 0, sizeof(*fixture));
  fixture->seg3_owner = _fmalloc(kFixtureRegionBytes + kSegmentBindAlignBytes);
  fixture->seg2_owner = _fmalloc(kFixtureRegionBytes + kSegmentBindAlignBytes);
  if (fixture->seg3_owner == 0 || fixture->seg2_owner == 0) {
    SceneFixtureRelease(fixture);
    return 0;
  }
  fixture->segments.seg3 = AlignParagraph(fixture->seg3_owner);
  fixture->segments.seg2 = AlignParagraph(fixture->seg2_owner);
  // The heap leaves in this memory what the last program had there. Without
  // clearing it, what a test forgot to set would depend on which test ran
  // before.
  _fmemset(fixture->segments.seg3, 0, kFixtureRegionBytes);
  _fmemset(fixture->segments.seg2, 0, kFixtureRegionBytes);
  BindSegments(&fixture->segments);
  return 1;
}

uint8_t SceneFixtureAllocateScratch(SceneFixture *fixture, uint16_t bytes) {
  if (bytes > (uint16_t)(0xffffu - kSegmentBindAlignBytes)) {
    return 0;
  }
  fixture->scratch_owner = _fmalloc((uint16_t)(bytes + kSegmentBindAlignBytes));
  if (fixture->scratch_owner == 0) {
    return 0;
  }
  fixture->segments.scratch = AlignParagraph(fixture->scratch_owner);
  _fmemset(fixture->segments.scratch, 0, bytes);
  BindSegments(&fixture->segments);
  return 1;
}

void SceneFixtureRelease(SceneFixture *fixture) {
  if (fixture->seg3_owner != 0) {
    _ffree(fixture->seg3_owner);
  }
  if (fixture->seg2_owner != 0) {
    _ffree(fixture->seg2_owner);
  }
  if (fixture->scratch_owner != 0) {
    _ffree(fixture->scratch_owner);
  }
  fixture->seg3_owner = 0;
  fixture->seg2_owner = 0;
  fixture->scratch_owner = 0;
  memset(&fixture->segments, 0, sizeof(fixture->segments));
  BindSegments(&fixture->segments);
}

void SceneFixtureStore(uint8_t __far *region, uint16_t offset,
                       const uint8_t *src, uint16_t length) {
  uint16_t index;

  for (index = 0; index < length; ++index) {
    region[offset + index] = src[index];
  }
}

void SceneFixtureStoreMission(SceneFixture *fixture, const uint8_t *src,
                              uint16_t length) {
  SceneFixtureStore(fixture->segments.seg3, kTheatreInstanceStreamBufferOffset,
                    src, length);
}

// The scene's models are resources 0x0208 to 0x020b, which resource_stub.c
// takes from the fixture's four views.
void SceneFixtureConfigure(SceneFixture *fixture, const GeometryView *base,
                           const GeometryView *ground,
                           const GeometryView *variant,
                           const GeometryView *wreck) {
  fixture->resources[0] = *base;
  fixture->resources[1] = *ground;
  fixture->resources[2] = *variant;
  fixture->resources[3] = *wreck;
  ResourceStubServe(fixture->resources, 0x0208, 4);
}

void SceneFixtureInitialize(SceneFixture *fixture) {
  BindSegments(&fixture->segments);
  SceneInitialize();
}

void SceneFixtureBuildSpatialTrees(void) {
  uint16_t group;

  for (group = 0; group < kSceneGroupCount; ++group) {
    // The clouds are in a plain list and have no tree.
    if (group != kSceneGroupClouds) {
      RebuildSpatialTree(&g_scene.groups[group]);
    }
  }
}
