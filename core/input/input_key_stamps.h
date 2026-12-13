/**************************************************************************/
/*  input_key_stamps.h                                                    */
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

#include "core/os/mutex.h"
#include "core/typedefs.h"

// ProjectBCI (BROKE-298): OS arrival times of key presses and releases, so the
// matching key InputEvent can carry the moment the key actually changed instead
// of the frame it was processed in.
//
// A platform listener (on its own thread) push()es one stamp per physical key
// transition as it arrives; the main thread take()s the oldest matching stamp
// when it turns the platform's key message into an InputEventKey. Matching is
// by an opaque per-platform key code (Windows: scancode | extended << 8) and the
// direction, oldest first, so auto-repeats pair up in order. A stamp is only
// handed out when it is plausible: not in the future, and at most MAX_AGE_USEC
// old. Stale stamps are dropped as they age out, and the queue never holds more
// than CAPACITY (oldest dropped first), so a key message that never comes (a
// key the OS swallowed) can't wedge it.
//
// Thread-safe: push() and take() lock.
class InputKeyStamps {
public:
	static constexpr uint64_t MAX_AGE_USEC = 500000; // 0.5 s
	static constexpr int CAPACITY = 256;

private:
	struct Stamp {
		uint32_t code = 0;
		bool pressed = false;
		uint64_t usec = 0;
	};

	Mutex mutex;
	Stamp ring[CAPACITY];
	int head = 0; // Oldest entry.
	int count = 0;

	_FORCE_INLINE_ int _at(int p_i) const { return (head + p_i) % CAPACITY; }

	// Drops stamps older than MAX_AGE_USEC from the oldest end. A stamp newer
	// than p_now_usec is kept: the listener can push one after the caller read
	// its clock, and it belongs to a key message that is still on its way.
	void _drop_stale(uint64_t p_now_usec) {
		while (count > 0) {
			const Stamp &s = ring[head];
			if (s.usec > p_now_usec || p_now_usec - s.usec <= MAX_AGE_USEC) {
				break;
			}
			head = (head + 1) % CAPACITY;
			count--;
		}
	}

public:
	void push(uint32_t p_code, bool p_pressed, uint64_t p_usec) {
		MutexLock lock(mutex);
		if (count == CAPACITY) {
			head = (head + 1) % CAPACITY;
			count--;
		}
		Stamp &s = ring[_at(count)];
		s.code = p_code;
		s.pressed = p_pressed;
		s.usec = p_usec;
		count++;
	}

	// The OS time of the oldest plausible stamp for this key transition, removed
	// from the queue; 0 when there is none (the caller keeps the frame time).
	uint64_t take(uint32_t p_code, bool p_pressed, uint64_t p_now_usec) {
		MutexLock lock(mutex);
		_drop_stale(p_now_usec);
		for (int i = 0; i < count; i++) {
			const int idx = _at(i);
			if (ring[idx].code != p_code || ring[idx].pressed != p_pressed) {
				continue;
			}
			const uint64_t usec = ring[idx].usec;
			if (usec > p_now_usec) {
				return 0; // From the future: not this message's.
			}
			// Close the gap: shift the newer entries down by one.
			for (int j = i; j < count - 1; j++) {
				ring[_at(j)] = ring[_at(j + 1)];
			}
			count--;
			return usec;
		}
		return 0;
	}

	int size() {
		MutexLock lock(mutex);
		return count;
	}

	void clear() {
		MutexLock lock(mutex);
		head = 0;
		count = 0;
	}
};
