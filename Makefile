# The one build description. Every module is named once, every image is a
# list of names, and implicit rules turn names into objects: `.c.obj` is the
# shipping small-model compile, `.asm.obj` the small-code assembly the
# shipping image links, and `.asm.o` the medium flavour every other image
# links. wmake picks an implicit rule by extension alone, which is why the two
# assembly flavours differ by extension rather than by directory.
CC = wcl
PYTHON = python3
# How i_video.c writes to the display where the original needed instructions of
# its own: `asm` (default) in inline assembly, `c` in C.
!ifndef DISPLAY_PRIMITIVES
DISPLAY_PRIMITIVES = asm
!endif
!ifeq DISPLAY_PRIMITIVES c
PRIMITIVE_CFLAGS = -dRETAL_DISPLAY_ASM=0
!else
PRIMITIVE_CFLAGS =
!endif

# ============================================================================
# Modules
# ============================================================================
# The game, in the shipping image's link order.
GAME = a_main a_fly i_dos i_pilot resource v_video i_video i_input i_irq &
    i_serial v_text c_pilot s_armament c_campaign f_menu f_pilot f_campaign &
    f_debrief f_authorize f_comms m_math m_sfx m_script s_entity r_render3d &
    r_frame s_objects r_view s_player cockpit s_sortie s_panelmsg s_combat &
    a_catalogue s_mission s_link
GAME_SOURCES = src/a_main.c src/a_fly.c src/i_dos.c &
    src/i_pilot.c src/resource.c src/v_video.c &
    src/i_video.c src/i_input.c src/i_irq.c &
    src/i_serial.c src/v_text.c src/c_pilot.c &
    src/s_armament.c src/c_campaign.c src/f_menu.c &
    src/f_pilot.c &
    src/f_campaign.c src/f_debrief.c &
    src/f_authorize.c src/f_comms.c src/m_math.c src/m_sfx.c &
    src/m_script.c &
    src/s_entity.c src/r_render3d.c src/r_frame.c &
    src/s_objects.c src/r_view.c src/s_player.c &
    src/cockpit.c src/s_sortie.c &
    src/s_panelmsg.c &
    src/s_combat.c src/a_catalogue.c &
    src/s_mission.c &
    src/s_link.c
GAME_OBJS = build/target/$(GAME: =.obj build/target/).obj
HEADERS = src/s_armament.h src/c_campaign.h &
    src/a_catalogue.h src/cockpit.h src/s_combat.h &
    src/s_entity.h &
    src/a_fly.h src/a_profile.h src/r_frame.h &
    src/s_sortie.h src/s_panelmsg.h src/i_input.h src/a_main.h &
    src/m_math.h src/m_value.h src/f_menu.h &
    src/s_mission.h src/s_objects.h &
    src/v_palette.h src/s_condition.h &
    src/c_pilot.h src/i_pilot.h src/s_player.h &
    src/v_pablit.h src/v_span.h &
    src/r_render3d.h &
    src/resource.h src/retal.h src/m_segments.h &
    src/m_sfx.h src/m_script.h &
    src/i_dos.h src/i_irq.h src/i_video.h &
    src/v_text.h src/v_video.h src/r_view.h &
    src/i_serial.h src/s_link.h src/f_comms.h &
    src/f_local.h src/f_pilot.h &
    src/r_local.h src/i_local.h &
    src/s_local.h

# The runtime members, in the shipping image's link order. i_start is the
# -zl entry the shipping image alone links; mw_process replaces Watcom's exit
# path in every image that keeps Watcom's startup except the flight profile,
# which never took it.
RUNTIME = i_arena i_start i_divide r_meshent mw_fileio mw_intvec mw_harderr &
    mw_process mw_dosinfo mw_vbios i_mouse
RUNTIME_OBJS = build/asm/$(RUNTIME: =.obj build/asm/).obj
# r_meshent is render3d's assembly half: it names the three mesh renderers,
# so every image lists it beside r_render3d.c.
RENDER3D_ASM = build/asm/r_meshent.o
MEDIUM_RUNTIME = i_arena mw_fileio mw_intvec mw_harderr mw_process i_divide &
    r_meshent mw_dosinfo mw_vbios i_mouse
MEDIUM_RUNTIME_OBJS = build/asm/$(MEDIUM_RUNTIME: =.o build/asm/).o
PROFILE_RUNTIME_OBJS = $(MEDIUM_RUNTIME_OBJS:build/asm/mw_process.o =)
# Every test image links these: the medium members less the arena, which the
# tests replace with memory they allocate, and less render3d's half.
TEST_RUNTIME_OBJS = build/asm/mw_fileio.o build/asm/mw_intvec.o &
    build/asm/mw_harderr.o build/asm/mw_process.o build/asm/i_divide.o &
    build/asm/mw_dosinfo.o build/asm/mw_vbios.o

# The EGA/VGA adapter model plus the golden-picture helper, linked into every
# test image that draws through DisplayHw*.
FAKE_DISPLAY = tests/fake_display_hardware.c tests/vga_adapter.c &
    tests/golden_canvas.c
TEST_SUPPORT = $(FAKE_DISPLAY) tests/inert_display_hardware.c &
    tests/scene_fixture.c tests/region_fixture.c tests/resource_stub.c &
    tests/cockpit_stub.c tests/render3d_stub.c tests/comms_stub.c tests/game_tick_stub.c
TEST_HEADERS = tests/fake_display_hardware.h tests/vga_adapter.h &
    tests/golden_canvas.h tests/scene_fixture.h tests/region_fixture.h &
    tests/cockpit_stub.h tests/resource_stub.h

# ============================================================================
# Flags
# ============================================================================
COMMON_CFLAGS = -q -bt=dos -2 -wx -we -zq -x -i=src &
    -i=$(%WATCOM)/h $(PRIMITIVE_CFLAGS)
# The shipping image links src/i_start.asm: omit Watcom's startup directives
# and stack-check failure path, then search clibs.lib only for compiler helpers.
# -otbmilran is -otexan without its inlining (-oe), so Watcom's inline toggle
# stays off and exactly the functions declared __inline are inlined, at any
# size (doc/port/watcom-inlining.md). -os stays: -ot overflows 64 KiB, and the
# balanced setting measured slower.
TARGET_CFLAGS = $(COMMON_CFLAGS) -ms -zm -otbmilran -os -s -zl -zls &
    -dRETAL_DOS_ENTRY=1 -dRETAL_FRAME_COUNTERS=0 $(RETAL_SIZE_FLAGS)
# wcl compiles into the current directory unless told otherwise; keep the
# intermediates in build/wcl so nothing downstream can mistake a leftover
# object for the one belonging to the linked image.
CFLAGS = $(COMMON_CFLAGS) -mm -otexan -fo=build/wcl/
# FLTPROF.EXE, for profilers, must have the same code as the game, or a profile
# would show the overhead of its own build. So these are TARGET_CFLAGS except
# for the memory model, which stays medium so the map can name code past 64 KiB.
# -s matters most: without it every function opens with a far call to the
# stack-check probe. -zm must not come along: in the medium model it gives
# every function its own segment, which turns intra-module calls far and
# collapses the map's per-module grouping. -zl/-zls stay off because this
# image keeps Watcom's startup and needs the default libraries.
PROFILE_CFLAGS = $(COMMON_CFLAGS) -mm -otbmilran -os -s -fo=build/wcl/
DEBUG_CFLAGS = $(COMMON_CFLAGS) -mm -od -d2 -fo=build/wcl/
DYNAMIC = -dRETAL_TEST_DYNAMIC_SEGMENTS=1
# Every test image is compiled the same way: medium model, regions bound by the
# test to memory it allocates, tests/ on the include path.
TEST_CFLAGS = $(CFLAGS) $(DYNAMIC) -i=tests
SHIP_LINK = -q -bt=dos -2 -ms -zl -zls @tools/eliminate.lnk &
    @tools/dos_arena.lnk @tools/dos_entry.lnk

.c: src;tests
.asm: src
.BEFORE
	@mkdir -p build/wcl

.c.obj:
	@mkdir -p $^:
	wcc $(TARGET_CFLAGS) -fo=$^@ $[@

.asm.obj:
	@mkdir -p $^:
	wasm -q -dRETAL_SMALL_CODE -fo=$^@ $[@

.asm.o:
	@mkdir -p $^:
	wasm -q -fo=$^@ $[@

# ============================================================================
# Images
# ============================================================================
TARGET = build/RETALC.EXE
DEBUG_TARGET = build/debug/RETALC.EXE
FLIGHT_PROFILE_TARGET = build/FLTPROF.EXE
LINK_FILES = tools/eliminate.lnk tools/dos_arena.lnk tools/dos_entry.lnk &
    tools/statics.lnk

all: .SYMBOLIC $(TARGET)

debug: .SYMBOLIC $(DEBUG_TARGET)

# Once an object lists its headers, wmake no longer looks at its source by
# itself. So the sources are listed too, and this Makefile for its flags.
$(GAME_OBJS): $(GAME_SOURCES) $(HEADERS) Makefile

$(TARGET): $(GAME_OBJS) $(RUNTIME_OBJS) $(LINK_FILES)
	$(CC) $(SHIP_LINK) -fm=build/RETALC.map -fe=$^@ $(GAME_OBJS) &
	    $(RUNTIME_OBJS)

# Medium-model profile image: keeps printf and Watcom's startup out of the
# shipping image. The linker map lets the sampler's raw CS:IP samples be
# attributed back to functions.
flight-prof: .SYMBOLIC $(FLIGHT_PROFILE_TARGET)

$(FLIGHT_PROFILE_TARGET): $(GAME_SOURCES) $(HEADERS) $(PROFILE_RUNTIME_OBJS) &
    $(LINK_FILES) Makefile
	$(CC) $(PROFILE_CFLAGS) -dRETAL_PROFILE_OUTPUT=1 @tools/statics.lnk &
	    @tools/dos_arena.lnk -fm=build/FLTPROF.map -fe=$^@ $(GAME_SOURCES) &
	    $(PROFILE_RUNTIME_OBJS)

$(DEBUG_TARGET): $(GAME_SOURCES) $(HEADERS) $(MEDIUM_RUNTIME_OBJS) &
    $(LINK_FILES) Makefile
	@mkdir -p $^:
	$(CC) $(DEBUG_CFLAGS) @tools/dos_arena.lnk -fm=build/debug/RETALC.map &
	    -fe=$^@ $(GAME_SOURCES) $(MEDIUM_RUNTIME_OBJS)

# ============================================================================
# Test images: one line each naming the test, its support files and the
# modules it links. Every image is compiled from source with TEST_CFLAGS and
# links TEST_RUNTIME_OBJS; the menu and title flows bind the eight regions
# through tests/region_fixture.c instead of loading the arena.
# ============================================================================
SRC_RESTEST = tests/resource_test.c src/resource.c
SRC_VGATEST = tests/vga_adapter_test.c tests/vga_adapter.c tests/golden_canvas.c
SRC_VIDTEST = tests/video_test.c tests/game_tick_stub.c $(FAKE_DISPLAY) src/v_video.c src/m_math.c src/m_sfx.c &
    src/s_entity.c
SRC_VIDSMOKE = tests/video_smoke.c tests/game_tick_stub.c src/i_dos.c src/v_video.c src/i_video.c &
    src/m_math.c src/m_sfx.c src/s_entity.c src/c_pilot.c
SRC_INPTEST = tests/input_test.c src/i_input.c
SRC_IRQSMOKE = tests/irq_smoke.c src/i_dos.c src/i_input.c src/i_irq.c &
    src/c_pilot.c src/m_math.c src/m_sfx.c src/s_entity.c build/asm/i_mouse.o
SRC_TEXTTEST = tests/text_test.c tests/game_tick_stub.c src/v_text.c src/m_script.c src/resource.c src/i_dos.c &
    src/v_video.c src/i_video.c src/m_math.c src/m_sfx.c src/s_entity.c src/c_pilot.c
SRC_PILOTEST = tests/pilot_test.c src/c_pilot.c src/f_pilot.c src/m_math.c src/m_sfx.c &
    src/s_entity.c
SRC_PILDOS = tests/pilot_dos_test.c src/c_pilot.c src/i_dos.c src/m_math.c src/m_sfx.c &
    src/s_entity.c src/i_pilot.c
SRC_ARMTEST = tests/armament_test.c src/s_armament.c src/c_pilot.c &
    src/m_math.c src/m_sfx.c src/s_entity.c
SRC_CAMPTEST = tests/campaign_test.c src/c_campaign.c src/s_sortie.c &
    src/c_pilot.c src/m_math.c src/m_sfx.c src/s_entity.c
SRC_RENDTEST = tests/render3d_test.c tests/game_tick_stub.c $(FAKE_DISPLAY) tests/cockpit_stub.c src/s_player.c &
    tests/resource_stub.c src/v_video.c src/s_entity.c src/m_math.c src/m_sfx.c src/r_render3d.c &
    $(RENDER3D_ASM) src/r_frame.c src/s_objects.c src/r_view.c src/s_sortie.c src/s_panelmsg.c &
    src/s_combat.c src/s_armament.c &
    src/s_mission.c src/s_link.c src/m_script.c src/i_serial.c
SRC_OBJTEST = tests/objects_test.c tests/scene_fixture.c src/s_player.c &
    tests/cockpit_stub.c tests/render3d_stub.c tests/resource_stub.c &
    src/s_entity.c src/m_math.c src/m_sfx.c src/s_objects.c src/c_campaign.c src/c_pilot.c src/s_sortie.c src/s_panelmsg.c &
    src/s_combat.c src/s_armament.c &
    src/a_catalogue.c src/s_mission.c src/s_link.c src/m_script.c src/i_serial.c
SRC_VIEWTEST = tests/view_test.c tests/game_tick_stub.c $(FAKE_DISPLAY) src/v_video.c src/s_entity.c src/s_player.c src/s_sortie.c src/s_panelmsg.c &
    src/m_math.c src/m_sfx.c src/r_view.c src/s_objects.c src/c_campaign.c src/c_pilot.c &
    tests/cockpit_stub.c tests/render3d_stub.c tests/resource_stub.c &
    src/s_combat.c src/s_armament.c &
    src/a_catalogue.c src/s_mission.c src/s_link.c src/m_script.c src/i_serial.c
SRC_FRAMETST = tests/frame_test.c tests/game_tick_stub.c $(FAKE_DISPLAY) tests/scene_fixture.c src/s_player.c &
    tests/cockpit_stub.c tests/resource_stub.c src/s_entity.c src/m_math.c src/m_sfx.c &
    src/s_objects.c src/s_sortie.c src/s_panelmsg.c src/r_render3d.c $(RENDER3D_ASM) &
    src/r_frame.c src/v_video.c src/r_view.c src/s_combat.c &
    src/s_armament.c src/s_mission.c &
    src/s_link.c src/m_script.c src/i_serial.c
SRC_COCKTEST = tests/cockpit_test.c tests/game_tick_stub.c $(FAKE_DISPLAY) tests/resource_stub.c src/s_player.c &
    tests/render3d_stub.c src/cockpit.c src/v_text.c src/m_script.c src/s_sortie.c src/s_panelmsg.c &
    src/s_entity.c src/m_math.c src/m_sfx.c src/v_video.c src/c_campaign.c &
    src/c_pilot.c src/s_combat.c src/s_objects.c src/s_armament.c &
    src/r_view.c src/s_mission.c src/s_link.c src/i_serial.c
SRC_COMBTEST = tests/combat_test.c tests/scene_fixture.c src/s_player.c &
    tests/cockpit_stub.c tests/render3d_stub.c tests/resource_stub.c &
    src/s_combat.c src/s_armament.c src/c_pilot.c src/s_entity.c &
    src/m_math.c src/m_sfx.c src/s_objects.c src/s_sortie.c src/s_panelmsg.c &
    src/a_catalogue.c src/s_mission.c src/s_link.c src/m_script.c src/i_serial.c
SRC_PLAYTEST = tests/player_test.c src/s_player.c src/m_math.c src/m_sfx.c src/s_entity.c &
    src/s_sortie.c src/s_panelmsg.c
SRC_MENUTEST = tests/menu_test.c tests/inert_display_hardware.c &
    tests/region_fixture.c src/resource.c src/i_dos.c src/v_video.c &
    src/v_text.c src/m_script.c src/i_input.c src/c_pilot.c src/s_armament.c src/c_campaign.c &
    src/f_menu.c src/f_pilot.c src/f_campaign.c src/f_debrief.c src/f_authorize.c &
    src/s_sortie.c src/m_math.c src/m_sfx.c src/s_entity.c src/i_pilot.c &
    tests/comms_stub.c
SRC_MAINTEST = tests/main_test.c tests/game_tick_stub.c tests/inert_display_hardware.c &
    tests/region_fixture.c src/resource.c src/i_dos.c src/v_video.c &
    src/i_input.c src/a_main.c src/i_pilot.c src/m_math.c src/m_sfx.c src/s_entity.c &
    src/c_pilot.c
SMOKE_IMAGES = RESTEST VGATEST VIDTEST VIDSMOKE INPTEST IRQSMOKE TEXTTEST &
    PILOTEST PILDOS ARMTEST CAMPTEST RENDTEST OBJTEST VIEWTEST FRAMETST &
    COCKTEST COMBTEST PLAYTEST
SMOKE_TARGETS = build/tests/$(SMOKE_IMAGES: =.EXE build/tests/).EXE
MENU_FLOW_TEST_TARGET = build/tests/MENUTEST.EXE
TITLE_FLOW_TEST_TARGET = build/tests/MAINTEST.EXE
TEST_TARGETS = $(SMOKE_TARGETS) $(MENU_FLOW_TEST_TARGET) &
    $(TITLE_FLOW_TEST_TARGET)
build/tests/RESTEST.EXE: $(SRC_RESTEST)
build/tests/VGATEST.EXE: $(SRC_VGATEST)
build/tests/VIDTEST.EXE: $(SRC_VIDTEST)
build/tests/VIDSMOKE.EXE: $(SRC_VIDSMOKE)
build/tests/INPTEST.EXE: $(SRC_INPTEST)
build/tests/IRQSMOKE.EXE: $(SRC_IRQSMOKE)
build/tests/TEXTTEST.EXE: $(SRC_TEXTTEST)
build/tests/PILOTEST.EXE: $(SRC_PILOTEST)
build/tests/PILDOS.EXE: $(SRC_PILDOS)
build/tests/ARMTEST.EXE: $(SRC_ARMTEST)
build/tests/CAMPTEST.EXE: $(SRC_CAMPTEST)
build/tests/RENDTEST.EXE: $(SRC_RENDTEST)
build/tests/OBJTEST.EXE: $(SRC_OBJTEST)
build/tests/VIEWTEST.EXE: $(SRC_VIEWTEST)
build/tests/FRAMETST.EXE: $(SRC_FRAMETST)
build/tests/COCKTEST.EXE: $(SRC_COCKTEST)
build/tests/COMBTEST.EXE: $(SRC_COMBTEST)
build/tests/PLAYTEST.EXE: $(SRC_PLAYTEST)
build/tests/MENUTEST.EXE: $(SRC_MENUTEST)
build/tests/MAINTEST.EXE: $(SRC_MAINTEST)
$(TEST_TARGETS): $(HEADERS) $(TEST_HEADERS) $(TEST_RUNTIME_OBJS) Makefile
	@mkdir -p $^:
	$(CC) $(TEST_CFLAGS) -fe=$^@ $(SRC_$^&) $(TEST_RUNTIME_OBJS)

# ============================================================================
# Checks and runs
# ============================================================================
# What can be checked without running the program. It also builds the profile
# image, which nothing else would.
check: .SYMBOLIC $(TARGET) $(FLIGHT_PROFILE_TARGET) format-check
	$(PYTHON) tools/check_toolchain.py toolchain.lock
	$(PYTHON) tests/check_mz.py $(TARGET)
	$(PYTHON) tools/check_single_text.py --reserve 100 build/RETALC.map
	$(PYTHON) tools/check_dos_arena.py build/RETALC.map $(TARGET)
	$(PYTHON) tools/check_no_heap_runtime.py build/RETALC.map

# The layout of the C source; skipped when the right clang-format is absent.
format-check: .SYMBOLIC
	$(PYTHON) tools/format.py --check

check-debug: .SYMBOLIC $(DEBUG_TARGET)
	$(PYTHON) tools/check_toolchain.py toolchain.lock
	$(PYTHON) tests/check_mz.py $(DEBUG_TARGET)
	$(PYTHON) tests/check_debug_info.py $(DEBUG_TARGET)

smoke: .SYMBOLIC $(TARGET) $(SMOKE_TARGETS)
	$(PYTHON) tools/dosbox.py smoke

# The tests that read the player's own copy of the game, and the drawing on an EGA.
smoke-original: .SYMBOLIC $(TARGET) $(MENU_FLOW_TEST_TARGET) $(TITLE_FLOW_TEST_TARGET) &
    build/tests/VIDSMOKE.EXE
	$(PYTHON) tools/dosbox.py video-smoke-ega
	$(PYTHON) tools/dosbox.py title-smoke
	$(PYTHON) tools/dosbox.py menu-smoke
	$(PYTHON) tools/dosbox.py flight-smoke

run: .SYMBOLIC $(TARGET)
	$(PYTHON) tools/dosbox.py run

flight: .SYMBOLIC $(TARGET)

flight-run: .SYMBOLIC $(TARGET)
	$(PYTHON) tools/dosbox.py flight-run

flight-arc-run: .SYMBOLIC $(FLIGHT_PROFILE_TARGET)
	$(PYTHON) tools/dosbox.py flight-arc-run

flight-smoke: .SYMBOLIC $(TARGET)
	$(PYTHON) tools/dosbox.py flight-smoke

flight-size: .SYMBOLIC $(TARGET)
	$(PYTHON) tools/profile_executable_size.py build/RETALC.map

debugger: .SYMBOLIC $(DEBUG_TARGET)
	$(PYTHON) tools/dosbox.py debug

machine-debugger: .SYMBOLIC $(TARGET)
	$(PYTHON) tools/dosbox.py machine-debug

video-run: .SYMBOLIC build/tests/VIDSMOKE.EXE
	$(PYTHON) tools/dosbox.py video-run

video-run-ega: .SYMBOLIC build/tests/VIDSMOKE.EXE
	$(PYTHON) tools/dosbox.py video-run-ega

video-smoke-ega: .SYMBOLIC build/tests/VIDSMOKE.EXE
	$(PYTHON) tools/dosbox.py video-smoke-ega

irq-smoke: .SYMBOLIC build/tests/IRQSMOKE.EXE
	$(PYTHON) tools/dosbox.py irq-smoke

title-run: .SYMBOLIC $(TARGET)
	$(PYTHON) tools/dosbox.py title-run

title-smoke: .SYMBOLIC $(TITLE_FLOW_TEST_TARGET)
	$(PYTHON) tools/dosbox.py title-smoke

menu-smoke: .SYMBOLIC $(MENU_FLOW_TEST_TARGET)
	$(PYTHON) tools/dosbox.py menu-smoke


clean: .SYMBOLIC
	rm -rf build
