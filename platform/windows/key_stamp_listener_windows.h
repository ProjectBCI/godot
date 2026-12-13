/**************************************************************************/
/*  key_stamp_listener_windows.h                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the       */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "core/input/input_key_stamps.h"
#include "core/os/mutex.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/templates/local_vector.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// ProjectBCI (BROKE-298): stamps keyboard presses and releases with the time
// they arrive, on a thread of its own, so a key InputEvent can carry when the
// key moved rather than when the main thread got to it (once per frame; the
// message's own GetMessageTime() is only ~15.6 ms resolution).
//
// The thread owns a message-only window that receives the process's keyboard
// Raw Input (RIDEV_INPUTSINK). Raw Input allows one target per device type per
// process, so while this runs the main window registers only the mouse, and
// the one thing it used keyboard Raw Input for (a key-up for each Shift, since
// Windows only reports the last one) is fed from here: take_shift_breaks().
//
// Keys that arrive while another process is in the foreground are dropped on
// the spot: the stamps only ever describe input this game receives.
class KeyStampListenerWindows {
	InputKeyStamps *stamps = nullptr;
	Thread thread;
	Semaphore started;
	bool registered = false; // Written by the thread before `started` posts.
	DWORD thread_id = 0;

	Mutex shift_mutex;
	LocalVector<USHORT> shift_breaks; // Make codes of released Shift keys.

	static void _thread_func(void *p_self);
	void _on_raw_input(HRAWINPUT p_input);

public:
	// Windows scancode (bits 16-23 of a WM_KEYDOWN lParam, or RAWKEYBOARD's
	// MakeCode) plus the extended flag (lParam bit 24, RI_KEY_E0): the key code
	// both sides agree on.
	static uint32_t key_code(USHORT p_make_code, bool p_extended) {
		return uint32_t(p_make_code & 0xFF) | (p_extended ? 0x100u : 0u);
	}

	// True when keyboard Raw Input now goes to this thread.
	bool start(InputKeyStamps *p_stamps);
	void stop();
	bool is_active() const { return registered; }

	// Shift releases seen since the last call (make codes), oldest first.
	void take_shift_breaks(LocalVector<USHORT> &r_codes);

	~KeyStampListenerWindows() { stop(); }
};
