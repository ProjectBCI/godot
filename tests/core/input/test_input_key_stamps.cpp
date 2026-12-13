/**************************************************************************/
/*  test_input_key_stamps.cpp                                             */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_input_key_stamps)

#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/input_key_stamps.h"

namespace TestInputKeyStamps {

// ProjectBCI (BROKE-298).

TEST_CASE("[InputKeyStamps] Takes the oldest stamp for the same key and direction") {
	InputKeyStamps s;
	s.push(0x1E, true, 1000);
	s.push(0x1E, false, 1100);
	s.push(0x1E, true, 1200); // Auto-repeat of the same key.
	CHECK(s.take(0x1E, true, 2000) == 1000);
	CHECK(s.take(0x1E, true, 2000) == 1200);
	CHECK(s.take(0x1E, false, 2000) == 1100);
	CHECK(s.take(0x1E, true, 2000) == 0);
	CHECK(s.size() == 0);
}

TEST_CASE("[InputKeyStamps] Other keys and directions are left alone") {
	InputKeyStamps s;
	s.push(0x1E, true, 1000);
	s.push(0x11E, true, 1050); // Same scancode, extended: another key.
	CHECK(s.take(0x11E, true, 2000) == 1050);
	CHECK(s.take(0x1E, false, 2000) == 0);
	CHECK(s.size() == 1);
	CHECK(s.take(0x1E, true, 2000) == 1000);
}

TEST_CASE("[InputKeyStamps] Stale stamps are dropped, never handed out") {
	InputKeyStamps s;
	s.push(0x1E, true, 1000);
	const uint64_t now = 1000 + InputKeyStamps::MAX_AGE_USEC + 1;
	CHECK(s.take(0x1E, true, now) == 0);
	CHECK(s.size() == 0);
}

TEST_CASE("[InputKeyStamps] A stamp newer than the caller's clock is kept, not matched") {
	InputKeyStamps s;
	s.push(0x1E, true, 5000);
	CHECK(s.take(0x1E, true, 4000) == 0);
	CHECK(s.size() == 1);
	CHECK(s.take(0x1E, true, 5000) == 5000);
}

TEST_CASE("[InputKeyStamps] A full queue drops its oldest stamp") {
	InputKeyStamps s;
	for (int i = 0; i < InputKeyStamps::CAPACITY + 1; i++) {
		s.push(uint32_t(i), true, 1000 + i);
	}
	CHECK(s.size() == InputKeyStamps::CAPACITY);
	CHECK(s.take(0, true, 2000) == 0); // Pushed out.
	CHECK(s.take(1, true, 2000) == 1001);
	CHECK(s.take(uint32_t(InputKeyStamps::CAPACITY), true, 2000) == uint64_t(1000 + InputKeyStamps::CAPACITY));
}

TEST_CASE("[InputKeyStamps] Taking from the middle keeps the order of the rest") {
	InputKeyStamps s;
	s.push(1, true, 100);
	s.push(2, true, 200);
	s.push(3, true, 300);
	CHECK(s.take(2, true, 1000) == 200);
	CHECK(s.take(1, true, 1000) == 100);
	CHECK(s.take(3, true, 1000) == 300);
}

TEST_CASE("[InputEvent] timestamp_usec and timestamp_from_os round-trip, and are not stored") {
	Ref<InputEventKey> k;
	k.instantiate();
	CHECK(k->get_timestamp_usec() == 0);
	CHECK_FALSE(k->is_timestamp_from_os());
	k->set_timestamp_usec(123456);
	k->set_timestamp_from_os(true);
	CHECK(k->get("timestamp_usec") == Variant(123456));
	CHECK(bool(k->get("timestamp_from_os")));

	List<PropertyInfo> props;
	k->get_property_list(&props);
	for (const PropertyInfo &p : props) {
		if (p.name == "timestamp_usec" || p.name == "timestamp_from_os") {
			CHECK_MESSAGE(!(p.usage & PROPERTY_USAGE_STORAGE), "a stamp must never be saved with an InputMap event");
		}
	}
}

} // namespace TestInputKeyStamps
