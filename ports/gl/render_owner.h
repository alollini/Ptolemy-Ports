/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: upstream's OpticsRenderOwner (src/optics/render_owner.h) for a host without Dispatch: one thread of our own has the
 * OpenGL context and does what the others ask, in order. on(): the asker waits for the answer. draw(): it does not. */
#pragma once
#include "renderer.h"
#include <atomic>
#include <deque>
#include <optional>
#include <thread>

typedef int dispatch_queue_t;
class OpticsRenderOwner {
	std::mutex lock;
	std::condition_variable changed, done;
	std::deque<std::function<void(void)>> work;
	size_t bytes = 0;
	bool closing = false, ending = false;
	std::string failure;
	std::atomic<bool> failed{false};
	std::thread thread;
	void serve();

  public:
	static constexpr size_t byteLimit = 64u << 20;
	OpticsRenderOwner() : thread([this] { serve(); }) {}
	~OpticsRenderOwner()
	{
		{ std::lock_guard<std::mutex> g(lock); ending = true; }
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
		bool ready = false;
		std::conditional_t<std::is_void_v<R>, char, std::optional<R>> result{};
		{
			std::unique_lock<std::mutex> g(lock);
			work.push_back([&] {
				if constexpr (std::is_void_v<R>)
					f();
				else
					result.emplace(f());
				std::lock_guard<std::mutex> h(lock);
				ready = true;
				done.notify_all();
			});
			changed.notify_one();
			done.wait(g, [&] { return ready; });
		}
		if constexpr (!std::is_void_v<R>)
			return std::move(*result);
	}
	void barrier() { on([] {}); }
	void wake() {}
	bool error(NSError_p *e)
	{
		if (!failed)
			return false;
		std::lock_guard<std::mutex> g(lock);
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
