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
/*
	sys_ps2.c -- PlayStation 2 sys driver
	
	by Nicolas Plourde a.k.a nic067 <nicolasplourde@hotmail.com>
	
	See http://www.ps2dev.org for all your ps2 coding need.
*/

#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <fileio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <signal.h>
#include <time.h>
#include <debug.h>

#include "quakedef.h"
#include "errno.h"
#include "ps2.h"
#include "ps2_gs.h"
#include "pad.h"

#ifdef _SOUND
#include "SDL.h"
#endif
cvar_t  sys_linerefresh = {"sys_linerefresh","0"};// set for entity display

qboolean			isDedicated;

//////////////////////////////////////////////////////////////////////////////////////
// SYSCALLS NECESSARY
//////////////////////////////////////////////////////////////////////////////////////
int H_EnableIntcHandler(int inter)
{
	__asm __volatile__  (
							"addiu  $3, $0, 0x0014  \n"      
							"syscall				\n"   
							"nop					\n"
						);
	return 0;
}
int H_DisableIntcHandler(int inter)
{
	__asm __volatile__  (
							"addiu  $3, $0, 0x0015  \n"      
							"syscall				\n"   
							"nop					\n"
						);
	return 0;
}

// LIST OF ID FOR INTERRUPTS

enum
{
INT_GS,
INT_SBUS,
INT_VBLANK_START,
INT_VBLANK_END,
INT_VIF0,
INT_VIF1,
INT_VU0,
INT_VU1,
INT_IPU,
INT_TIMER0,
INT_TIMER1
};

//////////////////////////////////////////////////////////////////////////////////////
// REGISTERS FOR TIMERS
//////////////////////////////////////////////////////////////////////////////////////

// timer T0
#define T0_COUNT      *((volatile unsigned long*)0x10000000)
#define T0_MODE         *((volatile unsigned long*)0x10000010)
#define T0_COMP         *((volatile unsigned long*)0x10000020)
#define T0_HOLD         *((volatile unsigned long*)0x10000030)

// timer T1
#define T1_COUNT      *((volatile unsigned long*)0x10000800)
#define T1_MODE         *((volatile unsigned long*)0x10000810)
#define T1_COMP         *((volatile unsigned long*)0x10000820)
#define T1_HOLD         *((volatile unsigned long*)0x10000830)

unsigned count_time=0;

//////////////////////////////////////////////////////////////////////////////////////
// interrupt handler
//////////////////////////////////////////////////////////////////////////////////////
int handlerItim(int ca)
{
	count_time+=1; // count in steps of 2 ms

	T0_MODE|=1024; // enable next interrupt
	return -1; // only this handler
}

#define TIME_MS 1.0
#define CLOCK_BUS 147456.0

int id_TIM; // id handler

void start_ps2_timer()
{
	T0_MODE=0; // disable timer
	id_TIM=AddIntcHandler(INT_TIMER0,handlerItim,0); // set handler
	H_EnableIntcHandler(INT_TIMER0); // enable handler

	count_time=0; // counter

	T0_COMP=(unsigned) (TIME_MS/(256.0/CLOCK_BUS)); //  adjust comparator to 2 ms
	T0_COUNT=0; // counter at zero
	T0_MODE=256+128+64+2; // set mode to clock=BUSCLK/256, reset to 0,count and interrupt if comparator equal...
}

void stop_ps2_timer()
{
	T0_MODE=0; // disable timer
	H_DisableIntcHandler(INT_TIMER0); // disable handler
	RemoveIntcHandler(INT_TIMER0,id_TIM); // kill handler
}
/*
===============================================================================

FILE IO

===============================================================================
*/

#define MAX_HANDLES 10
int sys_handles[MAX_HANDLES];

void inithandle (void)
{
	int i;
	
	for (i=1 ; i<MAX_HANDLES ; i++)
	{
		sys_handles[i] =-1;

	}
}

int findhandle (void)
{
	int i;
	
	for (i=1 ; i<MAX_HANDLES ; i++)
	{
		if(sys_handles[i] == -1)
		{
			return i;
		}
	}
	Sys_Error ("out of handles");
	return -1;
}

/*
================
filelength
================
*/
int filelength (int f)
{
	int end;
	
	end = lseek(f, 0, SEEK_END);
	lseek(f, 0, SEEK_SET);

	return end;
}

int Sys_FileOpenRead (char *path, int *hndl)
{
	int f;
	int i;
	
	i = findhandle ();

	f = open(path, O_RDONLY);
	if (f < 0)
	{
		*hndl = -1;
		return -1;
	}

	sys_handles[i] = f;
	*hndl = i;
	
	f = filelength(f);
	if (f < 0)
	{
		Sys_FileClose(i);
		*hndl = -1;
		return -1;
	}
		
	return f;
}

int Sys_FileOpenWrite (char *path)
{
	int    f;
	int             i;
	
	i = findhandle ();

	f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (f < 0)
		return -1;

	sys_handles[i] = f;
	
	return i;
}

void Sys_FileClose (int handle)
{
	if (handle <= 0 || handle >= MAX_HANDLES || sys_handles[handle] < 0)
		return;

	close(sys_handles[handle]);
	sys_handles[handle] = -1;
}

void Sys_FileSeek (int handle, int position)
{
	lseek(sys_handles[handle], position, SEEK_SET);
}

int Sys_FileRead (int handle, void *dest, int count)
{
	return read(sys_handles[handle], dest, count);
}

int Sys_FileWrite (int handle, void *data, int count)
{
	return write(sys_handles[handle], data, count);
}

int     Sys_FileTime (char *path)
{
	struct stat path_stat;

	if (stat(path, &path_stat) >= 0)
		return 1;
	
	return -1;
}

void Sys_mkdir (char *path)
{
	mkdir(path, 0777);
}


/*
===============================================================================

SYSTEM IO

===============================================================================
*/

void Sys_MakeCodeWriteable (unsigned long startaddr, unsigned long length)
{
}


void Sys_Error (char *error, ...)
{
	va_list         argptr;
	char            message[512];

	va_start (argptr,error);
	vsnprintf (message, sizeof(message), error, argptr);
	va_end (argptr);

	printf ("Sys_Error: %s\n", message);
	scr_printf ("\nERROR: %s\n", message);

	exit (1);
}

void Sys_Printf (char *fmt, ...)
{
	va_list         argptr;
	
	va_start (argptr,fmt);
	vprintf (fmt,argptr);
	va_end (argptr);
}

void Sys_Quit (void)
{    
    IOP_reset();
    __asm__ __volatile__(
    "	li $3, 0x04;"
    "	syscall;"
    "	nop;" );

}

float Sys_FloatTime (void)
{
	static clock_t base;
	static qboolean initialized;
	clock_t now;

	now = clock();
	if (!initialized)
	{
		base = now;
		initialized = true;
	}

	return (float)(now - base) / (float)CLOCKS_PER_SEC;
}

char *Sys_ConsoleInput (void)
{
	return NULL;
}

void Sys_Sleep (void)
{
}

void Sys_SendKeyEvents (void)
{
}

void Sys_HighFPPrecision (void)
{
}

void Sys_LowFPPrecision (void)
{
}

//=============================================================================

int main (int argc, char **argv)
{ 
	static quakeparms_t    parms;
	const char *base_path;
	float  time, oldtime, newtime;

	init_scr();

	//signal(SIGFPE, SIG_IGN);
	//SifInitRpc(0);
	base_path = loadmodules(argc, argv);
    #ifdef _SOUND
	 if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER) < 0)
	{
    Sys_Error("VID: Couldn't load SDL: %s", SDL_GetError());
    }
    #endif
/*
	if(mcInit(MC_TYPE_MC) < 0) 
	{
		printf("Failed to initialise memcard\n");
		SleepThread();
	}
*/
	inithandle();
	
	/* The immutable Software-colour replay pool lives in the executable BSS.
	 * Keep the total EE memory budget unchanged: reserving the same 512 KiB
	 * here prevents the 24 MiB Quake heap from crowding the loader/runtime at
	 * startup. A82-A84 grew BSS without compensating this allocation and
	 * returned to the PS2 Browser before Host_Init could become visible. */
	#ifdef PS2_GS_SOFTWARE_COLOR_DEFER
	parms.memsize = 24*1024*1024 - 512*1024;
	#else
	parms.memsize = 24*1024*1024;
	#endif
	#ifdef PS2_GS_VIEWMODEL_HEAP_RESERVE
	/* Full-frame weapon capture moved storage into BSS. Return that budget
	 * from Quake's arena so the larger executable still fits in EE RAM. */
	parms.memsize -= PS2_GS_VIEWMODEL_HEAP_RESERVE;
	#endif
	parms.membase = malloc (parms.memsize);
	if (!parms.membase)
		Sys_Error("Cannot allocate Quake arena (%i bytes)", parms.memsize);
	parms.basedir = (char *)base_path;

	COM_InitArgv (argc, argv);

	parms.argc = com_argc;
	parms.argv = com_argv;

	printf ("Host_Init\n");
	Host_Init (&parms);
	
	oldtime = Sys_FloatTime () - 0.1;
    while (1)
    {
// find time spent rendering last frame
        newtime = Sys_FloatTime ();
        time = newtime - oldtime;

		oldtime = newtime;

        Host_Frame (time);
    }
	stop_ps2_timer();
	
	return 0;
}
