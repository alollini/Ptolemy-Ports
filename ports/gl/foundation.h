/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the few things of Apple's Foundation, Dispatch and Metal that upstream's front end of the card names, for the C++
 * that objc.py makes of it. */
#pragma once
#include <pthread.h>
#include <time.h>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>
#ifdef _WIN32 // its own BOOL
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef near
#undef far
#else
typedef bool BOOL;
#endif
#define YES true
#define NO false
#define NSEC_PER_SEC 1000000000ull
#define NSEC_PER_MSEC 1000000ull
#ifndef __APPLE__
#define CLOCK_UPTIME_RAW CLOCK_MONOTONIC
static inline uint64_t clock_gettime_nsec_np(int clock) {
	timespec t;
	clock_gettime((clockid_t)clock, &t);
	return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
#endif

struct NSError {
	int code;
	std::string text;
	const char *localizedDescription;
	NSError(const std::string &t, int c) : code(c), text(t), localizedDescription(text.c_str()) {}
};
typedef std::shared_ptr<NSError> NSError_p;
struct NSData;
typedef std::shared_ptr<NSData> NSData_p, NSMutableData_p;
struct NSData {
	std::vector<uint8_t> all;
	size_t length() const { return all.size(); }
	const uint8_t *bytes() const { return all.data(); }
	uint8_t *mutableBytes() { return all.data(); }
	NSData_p mutableCopy() const { return std::make_shared<NSData>(*this); }
};
struct NSNumber { // a dictionary's
	double value;
	const NSNumber *operator->() const { return this; }
	double doubleValue() const { return value; }
};
struct NSDictionary : std::map<std::string, NSNumber> {
	NSNumber at(const char *name) const { auto i = find(name); return i == end() ? NSNumber{0} : i->second; }
};
typedef std::shared_ptr<NSDictionary> NSDictionary_p;

struct NSMutableString;
typedef std::shared_ptr<NSMutableString> NSMutableString_p;
template <class T> static inline T pp_text(T v) { return v; }
static inline const char *pp_text(const NSError_p &e) { return e ? e->localizedDescription : "?"; }
static inline std::string pp_plain(const char *format) { // "%@": everything here is C's text
	std::string f(format);
	for (size_t i = 0; (i = f.find("%@", i)) != f.npos; i++)
		f[i + 1] = 's';
	return f;
}
template <class... A> static inline std::string pp_format(const char *format, A... a) {
	const std::string f = pp_plain(format);
	std::string s(1023, 0);
	for (int n; (n = snprintf(&s[0], s.size() + 1, f.c_str(), a...)) > 0; s.resize((size_t)n))
		if ((size_t)n <= s.size()) {
			s.resize((size_t)n);
			return s;
		}
	return std::string();
}
struct NSMutableString {
	std::string text;
	static NSMutableString_p string() { return std::make_shared<NSMutableString>(); }
	template <class... A> static NSMutableString_p stringWithFormat(const char *f, const A &...a) {
		NSMutableString_p s = string();
		s->text = pp_format(f, pp_text(a)...);
		return s;
	}
	static NSMutableString_p stringWithString(const char *s) { return stringWithFormat("%s", s); }
	template <class... A> void appendFormat(const char *f, const A &...a) { text += pp_format(f, pp_text(a)...); }
};
static inline const char *pp_text(const NSMutableString_p &s) { return s->text.c_str(); }
struct NSString { // for one line of a log
	template <class... A> static const char *stringWithFormat(const char *f, const A &...a) {
		static thread_local std::string s[4];
		static thread_local unsigned next;
		return (s[next++ & 3] = pp_format(f, pp_text(a)...)).c_str();
	}
};
static inline const char *pp_text(const NSNumber &n) { return NSString::stringWithFormat("%g", n.value); }
template <class... A> static inline void NSLog(const char *f, const A &...a) { fprintf(stderr, "%s\n", pp_format(f, pp_text(a)...).c_str()); }

// ---- Dispatch
struct pp_semaphore {
	std::mutex lock;
	std::condition_variable changed;
	unsigned n = 0;
};
typedef std::shared_ptr<pp_semaphore> dispatch_semaphore_t;
typedef std::function<void(void)> dispatch_block_t;
enum { DISPATCH_TIME_NOW };
static inline dispatch_semaphore_t dispatch_semaphore_create(int) { return std::make_shared<pp_semaphore>(); }
static inline void dispatch_semaphore_signal(const dispatch_semaphore_t &s) {
	{ std::lock_guard<std::mutex> g(s->lock); s->n++; }
	s->changed.notify_one();
}
static inline int64_t dispatch_time(int, int64_t ns) { return ns; }
static inline void dispatch_semaphore_wait(const dispatch_semaphore_t &s, int64_t ns) {
	std::unique_lock<std::mutex> g(s->lock);
	if (s->changed.wait_for(g, std::chrono::nanoseconds(ns), [&] { return s->n; }))
		s->n--;
}

// ---- a number of 16 bits (Apple's clang has the type on every Mac: __fp16, which objc.py writes pp_half)
struct pp_half {
	uint16_t b;
	pp_half() {}
	explicit pp_half(float f) { // to the nearest, as the processors do it
		uint32_t u;
		memcpy(&u, &f, 4);
		const uint32_t sign = u >> 16 & 0x8000;
		u &= 0x7fffffff;
		if (u > 0x7f800000)
			b = (uint16_t)(sign | 0x7e00);
		else if (u >= 0x477ff000)
			b = (uint16_t)(sign | 0x7c00);
		else {
			const int e = (int)(u >> 23) - 112, shift = e > 0 ? 13 : 14 - e;
			const uint32_t m = e > 0 ? u - (112u << 23) : (u & 0x7fffff) | 0x800000;
			const uint32_t r = shift > 24 ? 0 : m >> shift, rest = shift > 24 ? 0 : m & ((1u << shift) - 1), half = 1u << (shift > 24 ? 0 : shift - 1);
			b = (uint16_t)(sign | (r + (rest > half || (rest == half && (r & 1)))));
		}
	}
	operator float() const {
		const uint32_t e = b >> 10 & 31, m = b & 1023;
		const float f = e == 31 ? (m ? NAN : INFINITY) : e ? ldexpf((float)(m | 1024), (int)e - 25) : ldexpf((float)m, -24);
		return b & 0x8000 ? -f : f;
	}
};

// ---- Metal
struct MTLDevice;
typedef MTLDevice *MTLDevice_p;
MTLDevice_p MTLCreateSystemDefaultDevice(void); // context.cpp: the OpenGL context, NULL: none
bool pp_gl_current(MTLDevice_p); // it serves the thread that asks
struct MTLClearColor { double red, green, blue, alpha; };
static inline MTLClearColor MTLClearColorMake(double r, double g, double b, double a) { return {r, g, b, a}; }
struct OpticsGPUCaps { bool hasUnifiedMemory, supportsFramebufferFetch; };
