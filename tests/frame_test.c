// frame_test.c: From the scene to the picture (r_frame.c): which entities are
// near enough to be drawn, in what order, and that they reach the screen.
//
// Expected values come from the original's instructions in objects.inc, unless
// said otherwise. Some are historical captures from the original program.

#include "r_frame.h"

#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "m_math.h"
#include "m_segments.h"
#include "m_value.h"
#include "fake_display_hardware.h"
#include "r_local.h"
#include "r_render3d.h"
#include "v_video.h"
#include "r_view.h"
#include "i_video.h"
#include "scene_fixture.h"
#include "s_entity.h"
#include "s_objects.h"
#include "s_player.h"
#include "s_sortie.h"

static unsigned failures;
static SceneFixture fixture;

#define CHECK(condition)                                             \
  do {                                                               \
    if (!(condition)) {                                              \
      printf("frame test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                    \
    }                                                                \
  } while (0)

// A model that is a single point, with a small disc at it: enough to see
// whether an entity is drawn.
static void InitializePointModel(uint8_t *geometry) {
  uint8_t index;

  memset(geometry, 0, 128);
  StoreLe16(geometry, 0x7fff);
  StoreLe16(geometry + 3, 0x7fff);
  for (index = 0; index < kModelLodCount; ++index) {
    StoreLe16(geometry + 6 + index * 4, 20);
    StoreLe16(geometry + 8 + index * 4, (uint16_t)(0x24 - (6 + index * 4)));
  }
  StoreLe16(geometry + 0x12, 100);
  StoreLe16(geometry + 0x18, 1);
  geometry[0x24] = 0;
  geometry[0x2b] = 0x20;
  geometry[0x2c] = 1;
  StoreLe16(geometry + 0x2d, 0);
  StoreLe16(geometry + 0x2f, 64);
  geometry[0x31] = 0;
}

static void InstallGeometry(const uint8_t *geometry, uint16_t length) {
  uint16_t index;

  for (index = 0; index < length; ++index) {
    fixture.segments.seg2[kSeg2PrimaryResourceBufferOffset + index] =
        geometry[index];
  }
  g_scene.geometry.length =
      (uint16_t)(kSeg2PrimaryResourceBufferOffset + length);
  g_scene.seg2_cursor = g_scene.geometry.length;
}

static void SetupEntity(uint16_t index, int16_t world_x, int16_t world_z) {
  SceneEntityRecord *record = &g_scene.entities[index];
  EntityPtr entity;
  uint8_t __based(RETAL_SEG3_SEGMENT) * bytes;
  uint8_t byte_index;

  record->entity = (EntityPtr)(kSceneEntityPoolStart + index * kEntityFullSize);
  record->group = kSceneGroupStatic;
  entity = SceneGetEntity(index);
  bytes = (uint8_t __based(RETAL_SEG3_SEGMENT) *)(uint16_t)entity;
  for (byte_index = 0; byte_index < kEntityFullSize; ++byte_index) {
    bytes[byte_index] = 0;
  }
  entity->model_desc = kSeg2PrimaryResourceBufferOffset;
  entity->draw_fn = SceneDrawDirect;
  entity->pos.x.i = world_x;
  entity->pos.z.i = world_z;
  if (index + 1 != g_scene.entity_count) {
    entity->next =
        (EntityPtr)(kSceneEntityPoolStart + (index + 1) * kEntityFullSize);
  }
}

// The search tree that finds what is near the player. At each step it goes by
// X, then Z, then X again.
static void CheckOriginalSpatialTransitions(void) {
  EntityPtr entity;

  memset(&g_scene, 0, sizeof(g_scene));
  SceneFixtureInitialize(&fixture);
  g_scene.entity_count = 3;
  g_scene.arena_used = (uint16_t)(kSceneEntityPoolStart + 3 * kEntityFullSize);
  g_scene.groups[kSceneGroupStatic].entity_list =
      (EntityPtr)kSceneEntityPoolStart;
  SetupEntity(0, 0, 0);
  SetupEntity(1, 10, 10);
  SetupEntity(2, 20, 0);

  // The second entity is east of the first. The third is east too, so it goes
  // under the second, where Z decides (InsertEntityIntoSpatialTree,
  // 3180..31a3).
  SceneRenderInitialize();
  SceneFixtureBuildSpatialTrees();
  entity = SceneGetEntity(0);
  CHECK(entity->tree_high == g_scene.entities[1].entity);
  entity = SceneGetEntity(1);
  CHECK(entity->tree_low == g_scene.entities[2].entity);
  CHECK(entity->tree_high == 0);

  // The same towards the west and one level deeper: X, then Z, then X again
  // (3180..31aa).
  g_scene.entity_count = 4;
  g_scene.arena_used = (uint16_t)(kSceneEntityPoolStart + 4 * kEntityFullSize);
  SetupEntity(0, 0, 0);
  SetupEntity(1, -10, 10);
  SetupEntity(2, -20, 20);
  SetupEntity(3, -15, 30);
  SceneRenderInitialize();
  SceneFixtureBuildSpatialTrees();
  entity = SceneGetEntity(0);
  CHECK(entity->tree_low == g_scene.entities[1].entity);
  entity = SceneGetEntity(1);
  CHECK(entity->tree_high == g_scene.entities[2].entity);
  entity = SceneGetEntity(2);
  CHECK(entity->tree_high == g_scene.entities[3].entity);
}

// Three entities ahead of the camera are found, sorted and drawn, the farthest
// first. Then the same scene over the instrument panel and on a missile's
// camera, and the edges of the area that is searched.
static void CheckOriginalCullAndOrder(void) {
  static uint8_t geometry_bytes[128];
  EntityPtr entity;

  memset(&g_scene, 0, sizeof(g_scene));
  memset(&g_view, 0, sizeof(g_view));
  memset(&g_player, 0, sizeof(g_player));
  InitializePointModel(geometry_bytes);
  SceneFixtureInitialize(&fixture);
  g_scene.entity_count = 3;
  g_scene.arena_used = (uint16_t)(kSceneEntityPoolStart + 3 * kEntityFullSize);
  g_scene.groups[kSceneGroupStatic].entity_list =
      (EntityPtr)kSceneEntityPoolStart;
  InstallGeometry(geometry_bytes, sizeof(geometry_bytes));
  SetupEntity(0, 0, 500);
  SetupEntity(1, 0, 700);
  SetupEntity(2, 0, 500);

  g_view.camera.matrix.right.x = 32764;
  g_view.camera.matrix.up.y = 32764;
  g_view.camera.matrix.forward.z = 32764;
  SceneRenderInitialize();
  SceneFixtureBuildSpatialTrees();
  CHECK(g_scene.groups[kSceneGroupStatic].spatial_root ==
        g_scene.entities[0].entity);
  entity = SceneGetEntity(0);
  CHECK(entity->tree_low == g_scene.entities[1].entity);
  entity = SceneGetEntity(1);
  CHECK(entity->tree_low == g_scene.entities[2].entity);

  SceneRenderCullAndOrder(&g_player.position, 1000, 0);
  CHECK(g_scene_render.visited_count == 3);
  CHECK(g_scene_render.visible_count == 3);
  CHECK(g_scene_render.culled_count == 0);
  // The drawing order is another tree: an entity's first_child is drawn before
  // it and its next_sibling after it. Entity 1 is the farthest, so the order is
  // 1, 2, 0. (333e..3368 build the tree, and DrawPassTree 3369..338a walks it.)
  CHECK(g_scene_render.pass_head == g_scene.entities[2].entity);
  entity = SceneGetEntity(2);
  CHECK(entity->first_child == g_scene.entities[1].entity);
  CHECK(entity->next_sibling == g_scene.entities[0].entity);
  entity = SceneGetEntity(1);
  CHECK(entity->first_child == 0);
  CHECK(entity->next_sibling == 0);
  entity = SceneGetEntity(0);
  CHECK(entity->first_child == 0);
  CHECK(entity->next_sibling == 0);

  // Historical capture from the original: the distance ahead of the camera and
  // the key it is sorted by (324a..3368).
  entity = SceneGetEntity(0);
  CHECK(entity->view.z.f == 63536);
  CHECK(entity->view.z.i == 249);
  CHECK(entity->sort_key == 299);
  entity = SceneGetEntity(1);
  CHECK(entity->view.z.f == 62736);
  CHECK(entity->view.z.i == 349);
  CHECK(entity->sort_key == 399);

  // Integration/port-safety check: a whole frame draws the background first,
  // then finds and draws the scene.
  g_view.viewport.right_x = 319;
  g_view.viewport.bottom_y_exclusive = 200;
  g_view.viewport.center_x = 160;
  g_view.viewport.center_y = 98;
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  g_player_aircraft_model = 0;
  FlightFrameDrawFixed(0);
  CHECK(g_flight_frame_result.visited_count == 3);
  CHECK(g_flight_frame_result.rendered_count == 3);
  CHECK(FakeDisplayPixel(0, 0) == 13);
  CHECK(FakeDisplayPixel(0, 199) == 11);

  // Behavior coverage: the bottom of the viewport is given as the first row of
  // the panel, not as the last row above it. One row less would lose the bottom
  // line of every filled shape, and the ground's colour would show under the
  // runway. Checked with the panel, where the two numbers differ (view.inc
  // a739).
  g_view.viewport.bottom_y_exclusive = 112;
  FakeDisplayReset();
  g_player_aircraft_model = 0;
  FlightFrameDrawFixed(0);
  CHECK(g_planar.bottom_y == 112);
  // The ground still ends above the panel, whose own rows are not touched.
  CHECK(FakeDisplayPixel(0, 111) == 11);
  CHECK(FakeDisplayPixel(0, 112) == 0);
  g_view.viewport.bottom_y_exclusive = 200;

  // The view from a missile, on the centre MFD, borrows the one viewport. Its
  // size and the table of rows are put back afterwards, but the camera stays
  // with the missile, as in the original (DrawMfdMissileCamScene, cockpit.inc
  // b4ff..b60c: b534..b55a and b5c2..b5da).
  {
    CameraState main_camera = g_view.camera;
    uint16_t row_0 = g_display.RowOffsetTable[0];
    uint16_t row_51 = g_display.RowOffsetTable[51];

    entity = SceneGetEntity(2);
    entity->pitch_idx = 0x0100;
    entity->heading_idx = 0x0200;
    entity->roll_idx = 0x0300;
    g_scene.player_missile_pool.active.entity_list = entity;
    FlightFrameDrawMissileMfd();
    CHECK(g_view.viewport.right_x == 319);
    CHECK(g_view.viewport.bottom_y_exclusive == 200);
    CHECK(g_view.viewport.center_x == 160);
    CHECK(g_view.viewport.center_y == 98);
    CHECK(g_view.camera.position.x.i == entity->pos.x.i);
    CHECK(g_view.camera.position.z.i == entity->pos.z.i);
    CHECK(g_view.camera.pitch_idx == (0x0100 ^ 0x07fe));
    CHECK(g_view.camera.heading_idx == (0x0200 ^ 0x07fe));
    CHECK(g_view.camera.roll_idx == (0x0300 ^ 0x07fe));
    CHECK(g_display.RowOffsetTable[0] == row_0);
    CHECK(g_display.RowOffsetTable[51] == row_51);
    g_scene.player_missile_pool.active.entity_list = 0;
    g_view.camera = main_camera;
  }

  // The area searched is a square. Its edges count as inside, and one unit
  // further is outside (WalkSpatialTreeInBox, 31b3..3249).
  g_scene.entity_count = 1;
  g_scene.arena_used = (uint16_t)(kSceneEntityPoolStart + kEntityFullSize);
  g_scene.groups[kSceneGroupStatic].entity_list =
      (EntityPtr)kSceneEntityPoolStart;
  SetupEntity(0, 100, 100);
  SceneRenderInitialize();
  SceneFixtureBuildSpatialTrees();
  SceneRenderCullAndOrder(&g_player.position, 100, 0);
  CHECK(g_scene_render.visited_count == 1);
  entity = SceneGetEntity(0);
  entity->pos.x.i = -100;
  entity->pos.z.i = -100;
  SceneRenderCullAndOrder(&g_player.position, 100, 0);
  CHECK(g_scene_render.visited_count == 1);
  entity->pos.x.i = 101;
  entity->pos.z.i = 0;
  SceneRenderCullAndOrder(&g_player.position, 100, 0);
  CHECK(g_scene_render.visited_count == 0);
  entity->pos.x.i = 0;
  entity->pos.z.i = -101;
  SceneRenderCullAndOrder(&g_player.position, 100, 0);
  CHECK(g_scene_render.visited_count == 0);
}

// Outside the war zone the scenery is no longer drawn, only cannon rounds, the
// player's missiles, chaff and flares. The clouds are not in that list, so they
// stay.
//
// Conformance oracle: CullAndSortScene (343e..34f3), which takes the shorter
// list OutOfWarZoneCullRoots when bit 0 of the player's state flags is set.
static void CheckOutOfWarZonePassList(void) {
  static uint8_t geometry_bytes[128];

  memset(&g_scene, 0, sizeof(g_scene));
  memset(&g_view, 0, sizeof(g_view));
  memset(&g_player, 0, sizeof(g_player));
  InitializePointModel(geometry_bytes);
  SceneFixtureInitialize(&fixture);
  g_scene.entity_count = 2;
  g_scene.arena_used = (uint16_t)(kSceneEntityPoolStart + 2 * kEntityFullSize);
  InstallGeometry(geometry_bytes, sizeof(geometry_bytes));
  SetupEntity(0, 0, 500);
  SetupEntity(1, 0, 500);
  // One entity in each list: SetupEntity links them all.
  SceneGetEntity(0)->next = 0;
  g_scene.entities[1].group = kSceneGroupClouds;
  g_scene.groups[kSceneGroupStatic].entity_list = g_scene.entities[0].entity;
  g_scene.groups[kSceneGroupClouds].entity_list = g_scene.entities[1].entity;
  g_view.camera.matrix.right.x = 32764;
  g_view.camera.matrix.up.y = 32764;
  g_view.camera.matrix.forward.z = 32764;
  SceneRenderInitialize();
  SceneFixtureBuildSpatialTrees();

  SceneRenderCullAndOrder(&g_player.position, 1000, 0);
  CHECK(g_scene_render.visited_count == 2);

  SceneRenderCullAndOrder(&g_player.position, 1000, 0x01);
  CHECK(g_scene_render.visited_count == 1);

  // The other seven flags do not matter (343e).
  SceneRenderCullAndOrder(&g_player.position, 1000, 0xfe);
  CHECK(g_scene_render.visited_count == 2);
}

// The player's own aircraft and its shadow are drawn only in the views from
// outside, and after ejecting. In the views from inside they are not.
//
// Behavior coverage: UpdatePlayerEntityAndShadow (33e8..343a), for all the view
// modes.
static void CheckPlayerAircraftViewModes(void) {
  static uint8_t geometry_bytes[128];
  EntityPtr shadow = PlayerShadowEntity();
  EntityPtr cannon = (EntityPtr)kSceneCannonRoundEntities;
  uint8_t mode;

  memset(&g_scene, 0, sizeof(g_scene));
  memset(&g_view, 0, sizeof(g_view));
  memset(&g_player, 0, sizeof(g_player));
  InitializePointModel(geometry_bytes);
  SceneFixtureInitialize(&fixture);
  InstallGeometry(geometry_bytes, sizeof(geometry_bytes));
  g_scene.aircraft_models[0].body.offset = kSeg2PrimaryResourceBufferOffset;
  g_scene.aircraft_models[0].body.length = sizeof(geometry_bytes);
  g_scene.aircraft_models[0].shadow.offset = kSeg2PrimaryResourceBufferOffset;
  g_scene.aircraft_models[0].shadow.length = sizeof(geometry_bytes);
  g_view.camera.matrix.right.x = 32764;
  g_view.camera.matrix.up.y = 32764;
  g_view.camera.matrix.forward.z = 32764;
  g_player.position.z.i = 500;
  g_player.pitch = 0x0123;
  g_player.heading = 0x0400;
  g_player.roll = 0x0567;
  SceneRenderInitialize();
  SceneFixtureBuildSpatialTrees();

  for (mode = 0; mode < kViewModeCount; ++mode) {
    uint8_t expected =
        (mode >= kViewModeBehindPlane && mode <= kViewModeBehindMissile) ||
                mode == kViewModeEjected
            ? 2
            : 0;

    SceneRenderCullAndOrder(&g_player.position, 1000, 0);
    g_player_aircraft_model = 0;
    g_view.mode = mode;
    // The aircraft's place is brought up to date in every view. Its flags stay
    // as they are, here with the value a script's burst leaves (33be..343e,
    // combat.inc 4101).
    PlayerEntity()->flags = 3;
    // Conformance: the shadow is put 8 units above the ground, and nothing else
    // of it changes, nor the cannon round next to it in memory (0c51 and 0ca2).
    // (3402..343a.)
    shadow->pos.y.f = 0xbeef;
    shadow->flags = 0x80;
    cannon->pos.x.i = 0x1234;
    cannon->pos.x.f = 0x5678;
    SceneRenderProjectPlayerAircraft(1);
    CHECK(PlayerEntity()->flags == 3);
    CHECK(shadow->flags == 0x80);
    CHECK(cannon->pos.x.i == 0x1234);
    CHECK(cannon->pos.x.f == 0x5678);
    if (expected != 0) {
      CHECK(shadow->pos.y.f == 0);
      CHECK(shadow->pos.y.i == -8);
    } else {
      CHECK(shadow->pos.y.f == 0xbeef);
    }
    CHECK(g_scene_render.visible_count == expected);
    CHECK((g_scene_render.pass_head != 0) == (expected != 0));
  }
  CHECK(PlayerEntity()->pos.z.i == 500);
  CHECK(PlayerEntity()->flags == 3);
  CHECK(PlayerEntity()->pitch_idx == 0x06dc);
  CHECK(PlayerEntity()->heading_idx == 0x03fe);
  CHECK(PlayerEntity()->roll_idx == 0x0567);
  CHECK(PlayerShadowEntity()->pos.y.i == -8);

  SceneRenderCullAndOrder(&g_player.position, 1000, 0);
  g_player_aircraft_model = 0;
  g_view.mode = kViewModeBehindPlane;
  SceneRenderProjectPlayerAircraft(1);
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  RendererBegin(&g_view.camera.matrix, 160, 98, 319, 200);
  SceneRenderDraw();
  CHECK(g_scene_render.rendered_count == 2);
}

// An enemy fighter is drawn turned as it flies, and is not only something to
// aim at.
//
// Behavior coverage: AttachModelToEntity gives the classes 0x52 and 0x53 the
// function RenderOrientedMesh (scene.inc 4590..45c8), and DrawPassTree calls it
// (3369..338a).
static void CheckAiFighterOrientedRender(void) {
  static uint8_t geometry_bytes[128];
  static FpVec3 player_position;
  EntityPtr entity;

  memset(&g_scene, 0, sizeof(g_scene));
  memset(&g_view, 0, sizeof(g_view));
  memset(&player_position, 0, sizeof(player_position));
  InitializePointModel(geometry_bytes);
  SceneFixtureInitialize(&fixture);
  g_scene.entity_count = 1;
  g_scene.arena_used = (uint16_t)(kSceneEntityPoolStart + kEntityFullSize);
  g_scene.groups[kSceneGroupAiFighter].entity_list =
      (EntityPtr)kSceneEntityPoolStart;
  InstallGeometry(geometry_bytes, sizeof(geometry_bytes));
  SetupEntity(0, 0, 500);
  g_scene.groups[kSceneGroupStatic].entity_list = 0;
  g_scene.entities[0].group = kSceneGroupAiFighter;
  g_scene.entities[0].entity->draw_fn = SceneDrawOriented;
  entity = SceneGetEntity(0);
  entity->rot.right.x = 32767;
  entity->rot.up.y = 32767;
  entity->rot.forward.z = 32767;
  g_view.camera.matrix.right.x = 32764;
  g_view.camera.matrix.up.y = 32764;
  g_view.camera.matrix.forward.z = 32764;

  SceneRenderInitialize();
  SceneFixtureBuildSpatialTrees();
  SceneRenderCullAndOrder(&player_position, 1000, 0);
  CHECK(g_scene_render.visible_count == 1);
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  RendererBegin(&g_view.camera.matrix, 160, 98, 319, 200);
  SceneRenderDraw();
  CHECK(g_scene_render.rendered_count == 1);
}

// An explosion is drawn at its place, with the first picture of its first size
// centred there.
//
// Behavior coverage: InitCannonAndExplosionPools (38ae..38ff),
// AddExplosionsToView (combat.inc 42db..4319) and RenderExplosion (render3d.inc
// ba77..bb0d).
static void CheckExplosionSpriteRender(void) {
  enum {
    kBankLength = 22100,
    kTierZeroScaledOffset = 0x404c + (0x404c >> 2)
  };
  static FpVec3 position;
  uint8_t __far *owner = _fmalloc(kBankLength + kSegmentBindAlignBytes);
  uint8_t __far *sprite_bank;

  CHECK(owner != 0);
  if (owner == 0) {
    return;
  }
  sprite_bank = AlignParagraph(owner);
  _fmemset(sprite_bank, 0, kBankLength);
  sprite_bank[kTierZeroScaledOffset] = 0x80;
  sprite_bank[kTierZeroScaledOffset + 1] = 0x80;
  memset(&g_scene, 0, sizeof(g_scene));
  memset(&g_view, 0, sizeof(g_view));
  memset(&position, 0, sizeof(position));
  SceneFixtureInitialize(&fixture);
  BindOneSegment(&g_seg6_segment, sprite_bank);
  g_view.camera.matrix.right.x = 32764;
  g_view.camera.matrix.up.y = 32764;
  g_view.camera.matrix.forward.z = 32764;
  position.z.i = 500;
  SceneRenderInitialize();
  SceneFixtureBuildSpatialTrees();
  SceneRenderCullAndOrder(&position, 1000, 0);
  g_game_tick = 10;
  SceneRenderProjectExplosion(&position, 73, 0);
  SetupVideoAndBuildScanlineTable(kVideoModeVga);
  FakeDisplayReset();
  RendererBegin(&g_view.camera.matrix, 160, 98, 319, 200);
  SceneRenderDraw();
  CHECK(g_scene_render.explosion_count == 1);
  CHECK(g_scene_render.rendered_count == 1);
  CHECK(FakeDisplayPixel(136, 74) == 1);
  _ffree(owner);
  BindOneSegment(&g_seg6_segment, 0);
}

// The wind moves the clouds. They are not moved one by one: a single drift is
// added up in each frame that has clouds, and taken off each cloud's position
// as it is drawn.
//
// Conformance. Independent source: CullAndSortScene (3471..34e5) for the drift,
// and fly.inc ef4d..ef5c for its speed, which is 40 + a byte, or twice that.
static void CheckCloudDrift(void) {
  static uint8_t geometry_bytes[128];
  EntityPtr cloud;

  memset(&g_scene, 0, sizeof(g_scene));
  memset(&g_view, 0, sizeof(g_view));
  memset(&g_player, 0, sizeof(g_player));
  InitializePointModel(geometry_bytes);
  SceneFixtureInitialize(&fixture);
  g_scene.entity_count = 1;
  g_scene.arena_used = (uint16_t)(kSceneEntityPoolStart + kEntityFullSize);
  InstallGeometry(geometry_bytes, sizeof(geometry_bytes));
  SetupEntity(0, 0, 500);
  cloud = SceneGetEntity(0);
  g_scene.groups[kSceneGroupClouds].entity_list = cloud;
  g_view.camera.matrix.right.x = 32764;
  g_view.camera.matrix.up.y = 32764;
  g_view.camera.matrix.forward.z = 32764;
  SceneRenderInitialize();
  g_frame_delta = 0x0200;
  g_scene_render.cloud_drift_x_rate = 132;
  g_scene_render.cloud_drift_z_rate = 466;
  g_scene_render.cloud_drift_x = 0;
  g_scene_render.cloud_drift_z = 0;
  SceneRenderCullAndOrder(&g_player.position, 1000, 0);
  CHECK(g_scene_render.cloud_drift_x == 0x0200ul * 132ul);
  CHECK(g_scene_render.cloud_drift_z == 0x0200ul * 466ul);
  CHECK(g_scene_render.visited_count == 1);

  // A cloud 100 units further north under a drift of 100 looks exactly like the
  // unmoved entity of CheckOriginalCullAndOrder. Neither its position nor the
  // camera's changes.
  g_frame_delta = 0;
  g_scene_render.cloud_drift_x = 0;
  g_scene_render.cloud_drift_z = (uint32_t)100 << 16;
  cloud->pos.z.i = 600;
  SceneRenderCullAndOrder(&g_player.position, 1000, 0);
  CHECK(cloud->view.z.i == 249 && cloud->view.z.f == 63536);
  CHECK(cloud->pos.z.i == 600);
  CHECK(g_view.camera.position.z.bits == 0);

  // Clouds are looked for up to 0x1000 units further than the 100 given here. A
  // drift of 5000 takes a cloud at the origin out of that square, and brings
  // one in that lies 5000 units north.
  g_scene_render.cloud_drift_z = (uint32_t)5000 << 16;
  cloud->pos.z.i = 0;
  SceneRenderCullAndOrder(&g_player.position, 100, 0);
  CHECK(g_scene_render.visited_count == 0);
  cloud->pos.z.i = 5000;
  SceneRenderCullAndOrder(&g_player.position, 100, 0);
  CHECK(g_scene_render.visited_count == 1);

  // Without clouds the drift does not grow.
  g_scene.groups[kSceneGroupClouds].entity_list = 0;
  g_frame_delta = 0x0200;
  SceneRenderCullAndOrder(&g_player.position, 100, 0);
  CHECK(g_scene_render.cloud_drift_z == (uint32_t)5000 << 16);
  g_frame_delta = 0;
  g_scene_render.cloud_drift_z = 0;
}

int main(void) {
  if (!SceneFixtureAllocate(&fixture)) {
    puts("retal-c frame tests: allocation failed");
    return 1;
  }
  CheckOriginalSpatialTransitions();
  CheckOriginalCullAndOrder();
  CheckOutOfWarZonePassList();
  CheckPlayerAircraftViewModes();
  CheckAiFighterOrientedRender();
  CheckExplosionSpriteRender();
  CheckCloudDrift();
  if (failures != 0) {
    SceneFixtureRelease(&fixture);
    printf("retal-c frame tests: %u failure(s)\n", failures);
    return 1;
  }
  SceneFixtureRelease(&fixture);
  puts("retal-c frame tests passed");
  return 0;
}
