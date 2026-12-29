// render3d_stub.c: Stands in for r_render3d.c in tests that create entities but
// do not draw them. An entity's record names the function that draws it, so the
// two must exist (scene.inc 45ac, 45ba). Nothing calls them.
#include "r_render3d.h"
#include "r_view.h"
#include "s_entity.h"

// Belongs to r_render3d.c.
SceneRenderState g_scene_render;
// Belongs to r_view.c. PostPanelMessageWithChime reads its mode.
ViewState g_view;

void __near SceneDrawDirect(EntityPtr entity) {
  (void)entity;
}

void __near SceneDrawOriented(EntityPtr entity) {
  (void)entity;
}
