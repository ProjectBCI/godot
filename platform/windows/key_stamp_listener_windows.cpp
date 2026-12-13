/**************************************************************************/
/*  key_stamp_listener_windows.cpp                                        */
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

#include "key_stamp_listener_windows.h"

#include "core/os/os.h"

static const wchar_t *KEY_STAMP_WINDOW_CLASS = L"GodotKeyStampListener";

bool KeyStampListenerWindows::start(InputKeyStamps *p_stamps) {
	if (thread.is_started()) {
		return registered;
	}
	stamps = p_stamps;
	registered = false;
	thread.start(_thread_func, this);
	started.wait(); // The thread reports whether registration took.
	if (!registered) {
		thread.wait_to_finish();
	}
	return registered;
}

void KeyStampListenerWindows::stop() {
	if (!thread.is_started()) {
		return;
	}
	if (thread_id != 0) {
		PostThreadMessageW(thread_id, WM_QUIT, 0, 0);
	}
	thread.wait_to_finish();
	thread_id = 0;
	registered = false;
}

void KeyStampListenerWindows::take_shift_breaks(LocalVector<USHORT> &r_codes) {
	MutexLock lock(shift_mutex);
	for (USHORT code : shift_breaks) {
		r_codes.push_back(code);
	}
	shift_breaks.clear();
}

void KeyStampListenerWindows::_on_raw_input(HRAWINPUT p_input) {
	// First thing: when the key arrived.
	const uint64_t now_usec = OS::get_singleton()->get_ticks_usec();

	RAWINPUT raw = {};
	UINT size = sizeof(raw);
	if (GetRawInputData(p_input, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1) {
		return;
	}
	if (raw.header.dwType != RIM_TYPEKEYBOARD) {
		return;
	}

	// Only this process's input: with RIDEV_INPUTSINK the thread also hears
	// keys typed into other programs. Drop those without keeping anything.
	DWORD fg_pid = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &fg_pid);
	if (fg_pid != GetCurrentProcessId()) {
		return;
	}

	const RAWKEYBOARD &kb = raw.data.keyboard;
	if (kb.MakeCode == KEYBOARD_OVERRUN_MAKE_CODE || (kb.Flags & RI_KEY_E1)) {
		return; // Overrun, or Pause/Break's E1 sequence: no key message pairs with it.
	}
	const bool pressed = !(kb.Flags & RI_KEY_BREAK);
	stamps->push(key_code(kb.MakeCode, kb.Flags & RI_KEY_E0), pressed, now_usec);

	if (kb.VKey == VK_SHIFT && !pressed) {
		MutexLock lock(shift_mutex);
		shift_breaks.push_back(kb.MakeCode);
	}
}

void KeyStampListenerWindows::_thread_func(void *p_self) {
	KeyStampListenerWindows *self = static_cast<KeyStampListenerWindows *>(p_self);
	self->thread_id = GetCurrentThreadId();

	HINSTANCE instance = GetModuleHandleW(nullptr);
	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = DefWindowProcW;
	wc.hInstance = instance;
	wc.lpszClassName = KEY_STAMP_WINDOW_CLASS;
	RegisterClassExW(&wc); // An earlier listener's class is fine too.

	HWND hwnd = CreateWindowExW(0, KEY_STAMP_WINDOW_CLASS, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
	if (hwnd != nullptr) {
		RAWINPUTDEVICE rid = {};
		rid.usUsagePage = 0x01; // HID_USAGE_PAGE_GENERIC
		rid.usUsage = 0x06; // HID_USAGE_GENERIC_KEYBOARD
		rid.dwFlags = RIDEV_INPUTSINK; // Never RIDEV_NOLEGACY: WM_KEYDOWN stays.
		rid.hwndTarget = hwnd;
		self->registered = RegisterRawInputDevices(&rid, 1, sizeof(rid)) != FALSE;
	}
	if (!self->registered) {
		if (hwnd != nullptr) {
			DestroyWindow(hwnd);
		}
		self->started.post();
		return;
	}
	self->started.post();

	MSG msg;
	while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
		if (msg.message == WM_INPUT) {
			self->_on_raw_input((HRAWINPUT)msg.lParam);
		}
		DispatchMessageW(&msg); // DefWindowProc frees the raw input data.
	}

	RAWINPUTDEVICE remove = {};
	remove.usUsagePage = 0x01;
	remove.usUsage = 0x06;
	remove.dwFlags = RIDEV_REMOVE;
	remove.hwndTarget = nullptr;
	RegisterRawInputDevices(&remove, 1, sizeof(remove));
	DestroyWindow(hwnd);
}
