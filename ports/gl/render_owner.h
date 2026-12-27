/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: upstream's OpticsRenderOwner (src/optics/render_owner.h) for a host without Dispatch: one thread of our own has the
 * OpenGL context and does what the others ask, in order. on(): the asker waits for the answer. draw(): it does not.
 *
 * A game asks for thousands of drawings a second. Until p5 each one took a lock twice, memory three times, and woke the thread, which
 * had gone to sleep since the last one: on a computer with many cores, more than the drawing itself. Now the places are made once and
 * for all, and who waits looks for a moment (LOOK) before it sleeps: nobody is woken in the middle of a picture. */
#pragma once
#include "renderer.h"
#include <atomic>
#include <chrono>
#include <deque>
#include <optional>
#include <thread>

typedef int dispatch_queue_t;
extern std::atomic<uint64_t> pp_gl_asked, pp_gl_waited; // context.cpp: how many times on() was asked, and the wait for its answers in ns
class OpticsRenderOwner {
	enum { ROOM = 256, LOOK = 40 /* microseconds */ };
	struct Job {
		void (*call)(void *); // on(); NULL: a drawing
		void *with;
		PtR2Renderer_p renderer;
		PtR2Program_p program;
		PtR2Target_p target;
		NSMutableArray_p textures;
		PtR2Raster raster;
		std::vector<uint8_t> vertex;
		std::vector<uint32_t> index;
		float vc[256 * 4], fc[32 * 4];
		uint32_t count;
		size_t stride, charge;
	};
	std::unique_ptr<Job[]> jobs{new Job[ROOM]()};
	std::atomic<uint32_t> asked{0}, served{0};
	std::atomic<size_t> bytes{0};
	std::atomic<int> idle{0}, waiting{0};		// the thread sleeps; so many askers do
	std::atomic<bool> closing{false}, ending{false}, failed{false};
	std::mutex asking, nap;				// one asker at a time; for the sleepers alone
	std::condition_variable changed, done;
	std::string failure;
	std::thread thread;
	template <class F> static bool look(F &&ready)
	{
		for (const auto end = std::chrono::steady_clock::now() + std::chrono::microseconds(LOOK); !ready();) {
			if (std::chrono::steady_clock::now() > end)
				return false;
#if defined(__x86_64__)
			__builtin_ia32_pause();
#endif
		}
		return true;
	}
	template <class F> void until(F &&ready)	// the thread has done so much
	{
		if (look(ready))
			return;
		std::unique_lock<std::mutex> g(nap);
		waiting++;
		done.wait(g, ready);
		waiting--;
	}
	Job &place(size_t charge)			// with "asking" held
	{
		until([&] { return failed || (asked - served < ROOM && (!bytes || bytes + charge <= byteLimit)); });
		return jobs[asked % ROOM];
	}
	void give()
	{
		asked++;
		if (idle) {
			std::lock_guard<std::mutex> g(nap);
			changed.notify_one();
		}
	}
	void serve();

  public:
	static constexpr size_t byteLimit = 64u << 20;
	OpticsRenderOwner() : thread([this] { serve(); }) {}
	~OpticsRenderOwner()
	{
		ending = true;
		{ std::lock_guard<std::mutex> g(nap); }
		changed.notify_all();
		thread.join();
	}
	bool enabled() const { return true; }
	dispatch_queue_t ownerQueue() const { return 0; }
	template <class F> auto on(F &&f) -> decltype(f())
	{
		using R = decltype(f());
		if (std::this_thread::get_id() == thread.get_id())
			return f();
		std::conditional_t<std::is_void_v<R>, char, std::optional<R>> result{};
		auto call = [&] {
			if constexpr (std::is_void_v<R>)
				f();
			else
				result.emplace(f());
		};
		uint32_t mine;
		{
			std::lock_guard<std::mutex> g(asking);
			until([&] { return asked - served < ROOM; });
			Job &j = jobs[asked % ROOM];
			j.call = [](void *x) { (*(decltype(call) *)x)(); };
			j.with = &call;
			mine = asked;
			give();
		}
		const auto from = std::chrono::steady_clock::now();
		until([&] { return (int32_t)(served - mine) > 0; });
		pp_gl_asked++, pp_gl_waited += (uint64_t)std::chrono::nanoseconds(std::chrono::steady_clock::now() - from).count();
		if constexpr (!std::is_void_v<R>)
			return std::move(*result);
	}
	void barrier() { on([] {}); }
	void wake() {}
	bool error(NSError_p *e)
	{
		if (!failed)
			return false;
		std::lock_guard<std::mutex> g(nap);
		if (e)
			*e = std::make_shared<NSError>(failure, 1);
		return true;
	}
	void clearError() { barrier(); failed = false; }
	void closeAdmission() { closing = true; }
	bool draw(const PtR2Renderer_p &renderer, const PtR2Program_p &program, const PtR2Target_p &target, const void *vertices, uint32_t count,
		size_t stride, const uint32_t *indices, uint32_t indexCount, const float *vc, size_t vcBytes, const float *fc, size_t fcBytes,
		const NSMutableArray_p &textures, BOOL linear, const PtR2Raster &raster, NSError_p *e);
};
