// scene_fixture.h: Memory and model data for tests that need a scene.

#ifndef RETAL_SCENE_FIXTURE_H
#define RETAL_SCENE_FIXTURE_H

#include "s_entity.h"
#include "m_segments.h"

typedef struct SceneFixture {
  uint8_t __far *seg3_owner;
  uint8_t __far *seg2_owner;
  uint8_t __far *scratch_owner;
  SegmentBindings segments;
  GeometryView resources[4];
} SceneFixture;

uint8_t SceneFixtureAllocate(SceneFixture *fixture);
uint8_t SceneFixtureAllocateScratch(SceneFixture *fixture, uint16_t bytes);
void SceneFixtureRelease(SceneFixture *fixture);
void SceneFixtureStore(uint8_t __far *region, uint16_t offset,
                       const uint8_t *src, uint16_t length);
void SceneFixtureStoreMission(SceneFixture *fixture, const uint8_t *src,
                              uint16_t length);
void SceneFixtureConfigure(SceneFixture *fixture, const GeometryView *base,
                           const GeometryView *ground,
                           const GeometryView *variant,
                           const GeometryView *wreck);
void SceneFixtureInitialize(SceneFixture *fixture);
// Port-safety scaffolding: builds each group's search tree for a scene that a
// test put together by hand, as RebuildSpatialTree (objects.inc 3146) does. A
// scene that was loaded has them already (scene.inc 45eb..45f7).
void SceneFixtureBuildSpatialTrees(void);

#endif  // RETAL_SCENE_FIXTURE_H
