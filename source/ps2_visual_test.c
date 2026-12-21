#include "quakedef.h"
#include "r_local.h"
#include "ps2_visual_test.h"
#include "ps2_a305p.h"
#include <malloc.h>
#include <screenshot.h>

#if !defined(PS2_DEMO2_THROUGHPUT) || defined(PS2_DEMO2_CHECKPOINTS)
static void save_frame(const char *name, unsigned address, unsigned width, unsigned height, unsigned format)
{
	static unsigned char *image;
	char path[80];
	FILE *file;
	if (width != 640 || height != 224 || format != 0)
		Sys_Error("Visual test requires a 640x224 PSMCT32 framebuffer");
	if (!image) image = memalign(64, width * height * 4);
	if (!image) Sys_Error("Could not allocate visual test readback buffer");
	/* PS2SDK puts the source base directly in BITBLTBUF, in 64-word units. */
	if (ps2_screenshot(image, address >> 6, 0, 0, width, height, format) < 0)
		Sys_Error("GS readback failed");
	snprintf(path, sizeof(path), "host:visual-%s.ppm", name);
	file = fopen(path, "wb");
	if (!file) Sys_Error("Cannot write %s", path);
	fprintf(file, "P6\n%u %u\n255\n", width, height);
	for (unsigned y = 0; y < height; ++y) {
		unsigned char rgb[640 * 3];
		for (unsigned x = 0; x < width; ++x)
			memcpy(rgb + x * 3, image + (y * width + x) * 4, 3);
		if (fwrite(rgb, 1, sizeof(rgb), file) != sizeof(rgb))
			Sys_Error("Incomplete visual frame %s", path);
	}
	if (fclose(file)) Sys_Error("Cannot close %s", path);
}
#endif

#ifdef PS2_DEMO2_THROUGHPUT
#ifdef PS2_A307P
/* Stock DEMO1-3 fit in 1200 entries including the extra EOF sample. */
#define DEMO2_CAPACITY 1200
#else
#define DEMO2_CAPACITY 2048
#endif
static struct {float start, ms; int water, native, presented, walks;} samples[DEMO2_CAPACITY];
static int count, finished;
#ifdef PS2_A305P
static unsigned trace[DEMO2_CAPACITY][AP_COUNT], scratch[AP_COUNT];
unsigned *ap_row = scratch, ap_mark, ap_stage;
#endif

void PS2_Demo2WorldWalk(void)
{
	if (count && !finished) ++samples[count-1].walks;
}

int PS2_VisualFrame(void)
{
	if (finished) return 1;
	if (cls.timedemo && host_framecount > cls.td_startframe) {
		if (count >= DEMO2_CAPACITY) Sys_Error("DEMO2 trace full");
		samples[count].start = Sys_FloatTime();
#ifdef PS2_A305P
		AP_Stage(AP_GAME);
		ap_row = trace[count];
#endif
		++count;
	}
	return 0;
}

void PS2_VisualTintSubmitted(void)
{
	if (count && !finished) samples[count-1].native = 1;
}

void PS2_VisualCapture(unsigned address, unsigned width, unsigned height, unsigned format)
{
	if (!count || finished) return;
	samples[count-1].ms = (Sys_FloatTime() - samples[count-1].start) * 1000;
	samples[count-1].water = r_frame_warped;
	samples[count-1].presented = 1;
#ifdef PS2_DEMO2_CHECKPOINTS
#ifdef PS2_A311P
	/* DEMO3 A311P late recoveries plus neighbouring native controls.
	 * Readbacks only run in a separate, untimed comparison pass. */
	static const int shots[] = {404,405,439,489,498,499,500,501,502,509,521,
		524,525,526,527,528,552,616,642,669,670,686,688,755,759,760,761,762,763,764,770,780,996,1045};
	static int next;
	if (next < sizeof(shots)/sizeof(shots[0]) && count == shots[next]) {
		char name[16];
		snprintf(name, sizeof(name), "%d", count);
		save_frame(name, address, width, height, format);
		++next;
	}
#else
	if (count == 458 || count == 709)
		save_frame(count == 458 ? "458" : "709", address, width, height, format);
#endif
#endif
#ifdef PS2_A305P
	ap_row[AP_RECOVERY] = r_world_scan_status;
	AP_Stage(AP_TAIL);
#endif
}

void PS2_Demo2Finish(int frames, float seconds)
{
	finished = 1;
	FILE *f = fopen("host:demo2.csv", "wb");
	if (!f) Sys_Error("Cannot write demo2.csv");
	fprintf(f, "%d,%.6f\n", frames, seconds);
	/* The final read discovers EOF and has no corresponding present. */
	for (int i=0; i<count-1; ++i)
		fprintf(f, "%.4f,%d,%d,%d,%d\n", samples[i].ms, samples[i].water,
			samples[i].native, samples[i].presented, samples[i].walks);
	if (fclose(f)) Sys_Error("Incomplete demo2.csv");
#ifdef PS2_A305P
#ifdef PS2_A307P
	f = fopen("host:a307p.bin", "wb");
#else
	f = fopen("host:a305p.bin", "wb");
#endif
	if (!f || fwrite(trace, sizeof(trace[0]), count-1, f) != count-1 || fclose(f))
		Sys_Error("Incomplete A305P trace");
#endif
	f = fopen("host:visual.done", "wb");
	if (!f) Sys_Error("Cannot write demo completion marker");
	fputs("complete\n", f);
	fclose(f);
}
#elif defined(PS2_RAMP_TEST)
double ps2_visual_notify_time;
static int ramp_step, ramp_ready;
enum { RAMP_COUNT = 300 };
int PS2_RampReference(void) { return (ramp_step % 150) >= 75; }
void PS2_VisualTintSubmitted(void) {}
int PS2_VisualFrame(void)
{
	if (cls.signon != SIGNONS || !cl.worldmodel || !cl.viewentity) return 0;
	if (ramp_step >= RAMP_COUNT) return 1;
	static entity_t brushes[7];
	const char *models[] = {"*25","*26","*27","*34","*35","*36","*37"};
	/* The four landing lights start switched off until trigger t11..t14. */
	for (int i=33; i<=35; ++i) {
		strcpy(cl_lightstyle[i].map,"m");
		cl_lightstyle[i].length=1;
	}
	cl_numvisedicts = 0;
	for (int i=0; i<7; ++i) {
		for (int j=1; j<MAX_MODELS && cl.model_precache[j]; ++j)
			if (!strcmp(cl.model_precache[j]->name,models[i])) brushes[i].model=cl.model_precache[j];
		if (!brushes[i].model) Sys_Error("Missing ramp model");
		cl_visedicts[cl_numvisedicts++]=&brushes[i];
	}
	entity_t *player=&cl_entities[cl.viewentity];
	player->origin[0]=1235;
	player->origin[1]=2200;
	player->origin[2]=-232;
	cl.viewheight=22;
	cl.viewangles[PITCH]=-4+(ramp_step%25)/5*3;
	cl.viewangles[YAW]=109+ramp_step%5*4;
	if (ramp_step >= 150) {
		player->origin[0]=480;
		player->origin[1]=-352+(ramp_step%25)/5*72;
		player->origin[2]=88;
		cl.viewangles[PITCH]=-25;
		cl.viewangles[YAW]=70+ramp_step%5*10;
	}
	cl.viewangles[ROLL]=0;
	Con_ClearNotify();
	Cvar_SetValue("gs_world_debug",(ramp_step/25)%3);
	ramp_ready=1;
	SCR_UpdateScreen();
	return 1;
}
void PS2_VisualCapture(unsigned address, unsigned width, unsigned height, unsigned format)
{
	if (!ramp_ready) return;
	ramp_ready=0;
	save_frame(va("ramp%d",ramp_step),address,width,height,format);
	if (++ramp_step==RAMP_COUNT) {
		FILE *f=fopen("host:visual.done","wb");
		if (!f) Sys_Error("Cannot write ramp completion marker");
		fputs("complete\n",f);
		fclose(f);
	}
}
#elif defined(PS2_LIFT_TEST)
double ps2_visual_notify_time;
static const char *const lift_names[] = {
	"low", "mask", "clearance", "side", "side-mask", "side-clearance",
	"moving", "raised", "raised-mask", "floor"
#ifdef PS2_HUD_OPTIONS
	, "options", "dot", "cross", "off"
#endif
};
static int lift_step, lift_ready;
void PS2_VisualTintSubmitted(void) {}

int PS2_VisualFrame(void)
{
	static entity_t lift;
	if (cls.signon != SIGNONS || !cl.worldmodel || !cl.viewentity) return 0;
	if (lift_step >= sizeof(lift_names)/sizeof(*lift_names)) return 1;
	if (!lift.model) {
		for (int i = 1; i < MAX_MODELS && cl.model_precache[i]; ++i)
			if (!strcmp(cl.model_precache[i]->name, "*15")) lift.model = cl.model_precache[i];
		if (!lift.model) Sys_Error("Missing E1M1 platform");
	}
	/* Freeze the camera and move the actual BSP model along its 66-unit
	 * travel. The clearance shot is an independent silhouette reference. */
	int side = lift_step >= 3 && lift_step <= 5;
	int high = lift_step >= 6 && lift_step <= 8;
	entity_t *player = &cl_entities[cl.viewentity];
	player->origin[0] = side ? 465 : 485;
	player->origin[1] = side ? 2080 : 1880;
	player->origin[2] = high ? -96 : -168;
	cl.viewheight = 22;
	cl.viewangles[PITCH] = high ? 25 : 22;
	cl.viewangles[YAW] = side ? -40 : 60;
	cl.viewangles[ROLL] = 0;
	lift.origin[2] = high ? (lift_step == 6 ? -33 : 0) : -66;
	if (lift_step == 2 || lift_step == 5) lift.origin[2] += 0.125f;
#ifdef PS2_HUD_OPTIONS
	/* Use menu key handlers, including cursor wrap and both adjustment directions. */
	if (lift_step >= 10)
	{
		extern void M_Menu_Options_f(void);
		/* Skip the startup console slide in the frozen test scene. */
		scr_con_current = 0;
		M_Menu_Options_f();
		if (lift_step == 10)
		{
			M_Keydown(K_UPARROW);
			M_Keydown(K_RIGHTARROW);
			M_Keydown(K_UPARROW);
			M_Keydown(K_ENTER);
		}
		else
		{
			if (lift_step == 12 || lift_step == 13)
			{
				M_Keydown(lift_step == 12 ? K_RIGHTARROW : K_LEFTARROW);
				if (lift_step == 13) M_Keydown(K_LEFTARROW);
				M_Keydown(K_DOWNARROW);
				M_Keydown(K_ENTER);
				M_Keydown(K_UPARROW);
			}
			M_Keydown(K_ESCAPE);
			M_Keydown(K_ESCAPE);
		}
	}
#endif
	cl_numvisedicts = lift_step >= 9 ? 0 : 1;
	cl_visedicts[0] = &lift;
	Cvar_SetValue("gs_world_debug", (lift_step == 1 || lift_step == 2 ||
		lift_step == 4 || lift_step == 5 || lift_step == 8) ? 2 : 0);
	Con_ClearNotify();
	lift_ready = 1;
	SCR_UpdateScreen();
	return 1;
}

void PS2_VisualCapture(unsigned address, unsigned width, unsigned height, unsigned format)
{
	if (!lift_ready) return;
	lift_ready = 0;
	save_frame(lift_names[lift_step], address, width, height, format);
	if (++lift_step == sizeof(lift_names)/sizeof(*lift_names)) {
		FILE *f = fopen("host:visual.done", "wb");
		if (!f) Sys_Error("Cannot write lift completion marker");
		fputs("complete\n", f);
		fclose(f);
	}
}
#else
enum { DRY, ENTER, LOOK_DOWN, LOOK_UP, MENU_OPEN, MENU_CLOSED, DONE };
static const char *const names[] = {
	"dry", "enter", "look-down", "look-up", "menu-open", "menu-closed"
};
static int step;
static float underwater_angles[3];
/* Freeze notify age with the scene while framebuffer readbacks run. */
double ps2_visual_notify_time;
static void visual_progress(const char *message)
{
	FILE *file = fopen("host:visual-progress.txt", "a");
	if (file) {
		fprintf(file, "%s\n", message);
		fclose(file);
	}
}

void PS2_VisualTintSubmitted(void)
{
	if (step == LOOK_DOWN) visual_progress("look-down native GS tint");
}

int PS2_VisualFrame(void)
{
	static int started;
	if (!started) {
		started = 1;
		visual_progress("host frame");
	}
	if (step == DONE) return 1;
	if (step < LOOK_DOWN) return 0;

	/* Keep the same server message and wave phase for the four views. */
	memcpy(cl.viewangles, underwater_angles, sizeof(underwater_angles));
	cl.viewangles[PITCH] = step == LOOK_DOWN ? 35 : -85;
	if ((step == MENU_OPEN && key_dest == key_game) ||
		(step == MENU_CLOSED && key_dest == key_menu)) {
		Key_Event(K_ESCAPE, true);
		Key_Event(K_ESCAPE, false);
	}
	SCR_UpdateScreen();
	return 1;
}

void PS2_VisualCapture(unsigned address, unsigned width, unsigned height, unsigned format)
{
	FILE *file;
	if (!cls.demoplayback || cls.signon != SIGNONS || step == DONE) return;
	if ((step == DRY && r_frame_warped) || (step != DRY && !r_frame_warped)) return;
	if ((key_dest == key_menu) != (step == MENU_OPEN)) return;
	if (step == ENTER) {
		ps2_visual_notify_time = host_time;
		memcpy(underwater_angles, cl.viewangles, sizeof(underwater_angles));
	}

	visual_progress(names[step]);
	save_frame(names[step], address, width, height, format);
	visual_progress("GS readback complete");
	if (++step == DONE) {
		file = fopen("host:visual.done", "wb");
		if (!file) Sys_Error("Cannot write visual test completion marker");
		fputs("complete\n", file);
		fclose(file);
	}
}
#endif
