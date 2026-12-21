/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
// in_ps2.c -- PS2 input driver.

#include <tamtypes.h>
#include <libkbd.h>
#include <libmouse.h>

#include "quakedef.h"
#include "in_ps2.h"
#include "pad.h"
#include "ps2.h"
PS2KbdRawKey key;
PS2MouseData mouse;
u32 ButtonDown;

static struct padButtonStatus buttonst;
static qboolean analog_ready, pad_game_frame;
static cvar_t move_deadzone = {"pad_move_deadzone", "14", true};
static cvar_t look_deadzone = {"pad_look_deadzone", "12", true};
static cvar_t look_speed = {"pad_look_speed", "5", true};
static cvar_t look_invert = {"pad_invert", "0", true};
float   mouse_x, mouse_y;
float   old_mouse_x, old_mouse_y;

cvar_t		_windowed_mouse = {"_windowed_mouse","0", true};
cvar_t		m_filter = {"m_filter","0", true};
static qboolean keyboard_available;
static qboolean mouse_available;
static qboolean l3_test_mode_down;
int ps2_l3_test_presses;
int ps2_l3_test_successes;

static void IN_PS2EnableTestMode(void)
{
	ps2_l3_test_presses++;
	if (Host_PS2TestLocal())
		ps2_l3_test_successes++;
	Con_Printf("L3 detected: request %i, applied %i\n",
		ps2_l3_test_presses, ps2_l3_test_successes);
}

void IN_Init (void)
{
	Cvar_RegisterVariable(&move_deadzone);
	Cvar_RegisterVariable(&look_deadzone);
	Cvar_RegisterVariable(&look_speed);
	Cvar_RegisterVariable(&look_invert);
	if (PS2_UsbInputAvailable())
	{
		keyboard_available = PS2KbdInit() != 0;
		mouse_available = PS2MouseInit() != 0;

		if (keyboard_available)
			PS2KbdSetReadmode(PS2KBD_READMODE_RAW);
		else
			printf("Failed to initialise PS2Kbd\n");

		if (mouse_available)
		{
			PS2MouseSetBoundary(0, 639, 0, 479);
			PS2MouseSetReadMode(PS2MOUSE_READMODE_ABS);
			PS2MouseSetPosition(320, 240);
			PS2MouseSetAccel(2.0);
			PS2MouseSetThres(4);
		}
		else
			printf("Failed to initialise PS2Mouse\n");
	}
	else
	{
		printf("USB keyboard and mouse disabled on host:; using gamepad input\n");
	}

	Setup_Pad();
	Wait_Pad_Ready();
	   
	mouse_x = 320; 
	mouse_y = 240;
	//mouse_avail = 1;
}

void IN_Shutdown (void)
{
   
}

void IN_Commands (void)
{
    
    qboolean isKeyDown = false;

	if (keyboard_available)
	{
		PS2KbdReadRaw(&key);

		if(key.state == PS2KBD_RAWKEY_DOWN)
			isKeyDown = true;

		switch(key.key)
		{
			case PS2_TAB: Key_Event(K_TAB, isKeyDown); break;
			case PS2_ESCAPE: Key_Event(K_ESCAPE, isKeyDown); break;
			case PS2_ENTER: Key_Event(K_ENTER, isKeyDown); break;
			case PS2_SPACE: Key_Event(K_SPACE, isKeyDown); break;
			case PS2_UPARROW: Key_Event(K_UPARROW, isKeyDown); break;
			case PS2_DOWNARROW: Key_Event(K_DOWNARROW, isKeyDown); break;
			case PS2_LEFTARROW: Key_Event(K_LEFTARROW, isKeyDown); break;
			case PS2_RIGHTARROW: Key_Event(K_RIGHTARROW, isKeyDown); break;
			case PS2_BACKSPACE: Key_Event(K_BACKSPACE, isKeyDown); break;
			case PS2_ALT: Key_Event(K_ALT, isKeyDown); break;
			case PS2_CTRL: Key_Event(K_CTRL, isKeyDown); break;
			case PS2_SHIFT: Key_Event(K_SHIFT, isKeyDown); break;
			case PS2_F1: Key_Event(K_F1, isKeyDown); break;
			case PS2_F1+1: Key_Event(K_F2, isKeyDown); break;
			case PS2_F1+2: Key_Event(K_F3, isKeyDown); break;
			case PS2_F1+3: Key_Event(K_F4, isKeyDown); break;
			case PS2_F1+4: Key_Event(K_F5, isKeyDown); break;
			case PS2_F1+5: Key_Event(K_F6, isKeyDown); break;
			case PS2_F1+6: Key_Event(K_F7, isKeyDown); break;
			case PS2_F1+7: Key_Event(K_F8, isKeyDown); break;
			case PS2_F1+8: Key_Event(K_F9, isKeyDown); break;
			case PS2_F1+9: Key_Event(K_F10, isKeyDown); break;
			case PS2_F1+10: Key_Event(K_F11, isKeyDown); break;
			case PS2_F1+11: Key_Event(K_F12, isKeyDown); break;
			case PS2_INS: Key_Event(K_INS, isKeyDown); break;
			case PS2_DEL: Key_Event(K_DEL, isKeyDown); break;
			case PS2_PGDN: Key_Event(K_PGDN, isKeyDown); break;
			case PS2_PGUP: Key_Event(K_PGUP, isKeyDown); break;
			case PS2_HOME: Key_Event(K_HOME, isKeyDown); break;
			case PS2_END: Key_Event(K_END, isKeyDown); break;
			case PS2_PAUSE: Key_Event(K_PAUSE, isKeyDown); break;
			default:Key_Event(us_keymap[key.key], isKeyDown);break;
		}
	}

	if (mouse_available)
	{
		PS2MouseRead(&mouse);

		if(mouse.buttons > 0)
		{
			switch(mouse.buttons)
			{
				case 1:	Key_Event(K_MOUSE1,1);Key_Event(K_MOUSE1,0);break;
				case 2: Key_Event(K_MOUSE2,1);Key_Event(K_MOUSE2,0);break;
				case 4: Key_Event(K_MOUSE3,1);Key_Event(K_MOUSE3,0);break;
				default:break;
			}
		}

		if(mouse.wheel > 0)
		{
			Key_Event(K_MWHEELUP,1);
			Key_Event(K_MWHEELUP,0);
		}
		else if(mouse.wheel < 0)
		{
			Key_Event(K_MWHEELDOWN,1);
			Key_Event(K_MWHEELDOWN,0);
		}
	}

	/* One sample for both buttons and axes. Digital packets lack stick bytes. */
	int state = padGetState(0, 0);
	int valid = (state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1) &&
		padRead(0, 0, &buttonst) && !buttonst.ok;
	int mode = valid ? buttonst.mode >> 4 : 0;
#if defined(PS2_VISUAL_TEST) && !defined(PS2_DEMO2_THROUGHPUT)
	static int logged_mode;
	if (valid && mode != logged_mode) {
		printf("PS2 pad mode %02x sticks %d %d %d %d\n", buttonst.mode,
			buttonst.ljoy_h, buttonst.ljoy_v, buttonst.rjoy_h, buttonst.rjoy_v);
		logged_mode = mode;
	}
#endif
	analog_ready = mode == PAD_TYPE_DUALSHOCK || mode == PAD_TYPE_ANALOG;
	pad_game_frame = key_dest == key_game;
	ButtonDown = valid ? (0xffff ^ buttonst.btns) : 0;
	/* Keep developer actions off a normal stick click. */
	qboolean test = (ButtonDown & (PAD_SELECT | PAD_L3)) == (PAD_SELECT | PAD_L3);
	if (test && !l3_test_mode_down && pad_game_frame && !cls.demoplayback)
		IN_PS2EnableTestMode();
	l3_test_mode_down = test;
	if (test) ButtonDown &= ~(PAD_SELECT | PAD_L3);
#ifdef PS2_SCENE_BENCH
/* PCSX2 host mode uses the controller for input. */
{
    static qboolean scene_chord_down;
    qboolean pressed = (ButtonDown & (PAD_SELECT | PAD_R3)) == (PAD_SELECT | PAD_R3);
    if (pressed && !scene_chord_down && key_dest == key_game)
        Cbuf_AddText("scene_bench\n");
    scene_chord_down = pressed;
    if (pressed) ButtonDown &= ~(PAD_SELECT | PAD_R3);
}
#endif
#if defined(PS2_SCENE_BENCH) || defined(PS2_GS_WARP)
/* Start and Triangle are two sources for the same menu key. */
{
    static qboolean menu_key_down;
    qboolean pressed = (ButtonDown & (PAD_START | PAD_TRIANGLE)) != 0;
    if (pressed != menu_key_down) {
        menu_key_down = pressed;
        Key_Event(K_ESCAPE, pressed);
    }
}
#endif
	/* Edge events per button keep chords and partial releases independent. */
	static const struct { unsigned mask; int key; } bindings[] = {
		{PAD_LEFT,K_LEFTARROW}, {PAD_RIGHT,K_RIGHTARROW},
		{PAD_UP,K_UPARROW}, {PAD_DOWN,K_DOWNARROW},
		{PAD_SELECT,K_TAB}, {PAD_SQUARE,K_SLA}, {PAD_CROSS,K_ENTER},
		{PAD_CIRCLE,K_SHIFT}, {PAD_R1,K_MOUSE1}, {PAD_L1,K_MOUSE3},
		{PAD_R2,K_F9}, {PAD_L2,K_F6}, {PAD_R3,K_Y},
#if !defined(PS2_SCENE_BENCH) && !defined(PS2_GS_WARP)
		{PAD_START,K_PAUSE}, {PAD_TRIANGLE,K_ESCAPE},
#endif
	};
	static unsigned previous, menu_direction, blocked;
	static qboolean menu_armed;
	unsigned buttons = ButtonDown;

	/* Require neutral on menu entry. One dominant axis, with hysteresis. */
	if (key_dest == key_menu && analog_ready && !pad_game_frame) {
		int x = (int)buttonst.ljoy_h - 128, y = (int)buttonst.ljoy_v - 128;
		if (abs(x) < 40 && abs(y) < 40) {
			menu_armed = true;
			menu_direction = 0;
		} else if (menu_armed && (abs(x) >= 70 || abs(y) >= 70)) {
			menu_direction = abs(x) > abs(y) ? (x < 0 ? PAD_LEFT : PAD_RIGHT)
				: (y < 0 ? PAD_UP : PAD_DOWN);
			menu_armed = false;
		}
		buttons |= menu_direction;
	} else {
		menu_direction = 0;
		menu_armed = false;
	}
	if (key_dest == key_menu) {
		unsigned allowed = PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN | PAD_CROSS;
		blocked |= buttons & ~allowed;
		buttons &= allowed;
	}
	if (pad_game_frame != (key_dest == key_game)) blocked |= ButtonDown;
	blocked &= ButtonDown;
	buttons &= ~blocked;
	for (unsigned i = 0; i < sizeof(bindings)/sizeof(bindings[0]); ++i) {
		if ((previous ^ buttons) & bindings[i].mask)
			Key_Event(bindings[i].key, (buttons & bindings[i].mask) != 0);
	}
	/* Enter can also leave a menu. Release its virtual key before gameplay. */
	if (!pad_game_frame && key_dest == key_game && buttons) {
		blocked |= ButtonDown;
		for (unsigned i = 0; i < sizeof(bindings)/sizeof(bindings[0]); ++i)
			if (buttons & bindings[i].mask) Key_Event(bindings[i].key, false);
		buttons = 0;
	}
	previous = buttons;
}

static float PadClamp(float low, float value, float high)
{
	return value < low ? low : value > high ? high : value;
}

typedef struct { float x, y; } stick_t;

static stick_t ReadStick(int h, int v, float dead_percent, int look)
{
	/* Both common resting values (127 and 128) are exactly neutral. */
	float x = (h < 128 ? h - 127 : h - 128) / 127.0f;
	float y = (v < 128 ? v - 127 : v - 128) / 127.0f;
	float dead = PadClamp(0.0f, dead_percent, 30.0f) * 0.01f;
	float len2 = x*x + y*y;
	if (len2 <= dead*dead) return (stick_t){0,0};
	float len = sqrtf(len2);
	float amount = (len - dead) / (0.95f - dead);
	if (amount > 1.0f) amount = 1.0f;
	/* Fine control around center, immediate response, no frame smoothing. */
	if (look) amount *= 0.25f + 0.75f * amount;
	float scale = amount / len;
	return (stick_t){x * scale, y * scale};
}

void IN_Move (usercmd_t *cmd)
{
	if (!pad_game_frame || key_dest != key_game || cls.demoplayback || cl.paused ||
		cl.intermission) return;
	if (analog_ready) {
		stick_t move = ReadStick(buttonst.ljoy_h, buttonst.ljoy_v, move_deadzone.value, 0);
		stick_t look = ReadStick(buttonst.rjoy_h, buttonst.rjoy_v, look_deadzone.value, 1);
		float speed = move.y > 0 ? cl_backspeed.value : cl_forwardspeed.value;
		if (in_speed.state & 1) speed *= cl_movespeedkey.value;
		if (speed > 320.0f) speed = 320.0f;
		cmd->forwardmove -= move.y * speed;
		cmd->sidemove += move.x * speed;

		float rate = 80.0f + 32.0f * PadClamp(0.0f, look_speed.value, 10.0f);
		float turn = rate * (float)host_frametime;
		cl.viewangles[YAW] -= look.x * turn;
		cl.viewangles[PITCH] += look.y * turn * (look_invert.value ? -0.70f : 0.70f);
		cl.viewangles[PITCH] = PadClamp(-70.0f, cl.viewangles[PITCH], 80.0f);
		V_StopPitchDrift();
		cl.driftmove = 0;
	}
#ifdef _MOUSE
	if (!mouse_available) return;
	PS2MouseRead(&mouse);
	mouse_x = mouse.x - 320;
	mouse_y = mouse.y - 240;
	PS2MouseSetPosition(320, 240);
	float dx = mouse_x, dy = mouse_y;
	if (m_filter.value) {
		mouse_x = (mouse_x + old_mouse_x) * 0.5f;
		mouse_y = (mouse_y + old_mouse_y) * 0.5f;
	}
	old_mouse_x = dx;
	old_mouse_y = dy;
	mouse_x *= sensitivity.value;
	mouse_y *= sensitivity.value;
   
	if ( (in_strafe.state & 1) || (lookstrafe.value && (in_mlook.state & 1) ))
		cmd->sidemove += m_side.value * mouse_x;
	else
		cl.viewangles[YAW] -= m_yaw.value * mouse_x;
	if (in_mlook.state & 1)
		V_StopPitchDrift ();
   
	if ( (in_mlook.state & 1) && !(in_strafe.state & 1)) {
		cl.viewangles[PITCH] += m_pitch.value * mouse_y;
		if (cl.viewangles[PITCH] > 80)
			cl.viewangles[PITCH] = 80;
		if (cl.viewangles[PITCH] < -70)
			cl.viewangles[PITCH] = -70;
	} else {
		if ((in_strafe.state & 1) && noclip_anglehack)
			cmd->upmove -= m_forward.value * mouse_y;
		else
			cmd->forwardmove -= m_forward.value * mouse_y;
	}
	mouse_x = mouse_y = 0.0;
#endif
}
