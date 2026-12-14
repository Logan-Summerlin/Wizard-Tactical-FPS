// Job system (PROJECT_PLAN 5.5): a small pool of worker threads (1-2 on the
// minimum spec) for load-time decoding, particle simulation and animation
// sampling.
//
//   grim::JobCounter counter;
//   grim::jobs_submit(decode_texture, &request, &counter);
//   grim::jobs_wait(&counter);          // the waiting thread runs jobs too
//
//   grim::jobs_parallel_for(particle_count, 256,
//       [](u32 begin, u32 end, void* user) { ... }, &system);
//
// jobs_init(0) (or never calling jobs_init) runs every job inline on the
// submitting thread, which keeps single-threaded builds and tests simple.
// The queue holds 4096 jobs; when it is full the job runs inline.
// Jobs must not block on other jobs except through jobs_wait.
#pragma once

#include <atomic>

#include "engine/core/types.h"

namespace grim {

using JobFn = void (*)(void* user);
using ParallelForFn = void (*)(u32 begin, u32 end, void* user);

struct JobCounter {
    std::atomic<i32> pending{0};

    bool done() const { return pending.load(std::memory_order_acquire) == 0; }
};

// Starts `worker_count` worker threads (0 = run jobs inline). Calling it
// again restarts the pool with the new count.
void jobs_init(i32 worker_count);
// Finishes all queued jobs and joins the workers.
void jobs_shutdown();
i32 jobs_worker_count();
// Suggested worker count for this machine: hardware threads - 1, clamped to
// [1, 2] on the minimum spec target (PROJECT_PLAN 5.5); 0 on single-core.
i32 jobs_default_worker_count();

// Queues fn(user). `counter` (may be null) is incremented now and decremented
// when the job finishes.
void jobs_submit(JobFn fn, void* user, JobCounter* counter);
// Blocks until counter->pending reaches zero, running queued jobs meanwhile.
void jobs_wait(JobCounter* counter);
// Splits [0, count) into batches of `batch` items (0 picks a batch size) and
// runs fn on them across the workers and the calling thread. Returns when all
// batches are done.
void jobs_parallel_for(u32 count, u32 batch, ParallelForFn fn, void* user);

// Index of the calling thread: 0 for non-worker threads, 1..N for workers.
i32 jobs_thread_index();

}  // namespace grim
