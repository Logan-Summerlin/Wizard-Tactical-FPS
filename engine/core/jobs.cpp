// Job system (see jobs.h): one mutex-protected ring queue, N workers.
// Deliberately simple: jobs are coarse (decode a texture, simulate a batch of
// particles), so a lock per job is negligible next to the work itself.
#include "engine/core/jobs.h"

#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

#include "engine/core/log.h"
#include "engine/core/profile.h"

namespace grim {
namespace {

constexpr u32 kQueueCapacity = 4096;
constexpr i32 kMaxWorkers = 16;

struct Job {
    JobFn fn;
    void* user;
    JobCounter* counter;
};

struct JobSystem {
    std::mutex mutex;
    std::condition_variable work_cv;  // workers: a job was queued or shutdown
    std::condition_variable done_cv;  // waiters: a job finished or was queued
    Job queue[kQueueCapacity] = {};
    u32 head = 0;
    u32 count = 0;
    bool stopping = false;
    std::thread workers[kMaxWorkers];
    std::atomic<i32> worker_count{0};

    JobSystem() = default;
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    // Safety net if jobs_shutdown() was never called: joinable std::threads
    // would otherwise terminate the process during static destruction.
    ~JobSystem() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        work_cv.notify_all();
        for (std::thread& t : workers) {
            if (t.joinable()) t.join();
        }
    }
};

JobSystem& job_system() {
    static JobSystem s;
    return s;
}

thread_local i32 t_thread_index = 0;

// Must be called with the mutex held and count > 0.
Job pop_locked(JobSystem& s) {
    const Job job = s.queue[s.head];
    s.head = (s.head + 1) % kQueueCapacity;
    --s.count;
    return job;
}

void run_job(JobSystem& s, const Job& job) {
    job.fn(job.user);
    if (job.counter) job.counter->pending.fetch_sub(1, std::memory_order_acq_rel);
    // Taking the mutex orders this notification after any waiter's
    // predicate check, so no wake-up is lost.
    { std::lock_guard<std::mutex> lock(s.mutex); }
    s.done_cv.notify_all();
}

void worker_main(i32 index) {
    t_thread_index = index;
    char name[32];
    std::snprintf(name, sizeof(name), "worker %d", index);
    GRIM_PROFILE_THREAD(name);
    JobSystem& s = job_system();
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(s.mutex);
            s.work_cv.wait(lock, [&s] { return s.stopping || s.count > 0; });
            if (s.count == 0) return;  // stopping and drained
            job = pop_locked(s);
        }
        run_job(s, job);
    }
}

struct ParallelForShared {
    ParallelForFn fn;
    void* user;
    u32 count;
    u32 batch;
    u32 batches;
    std::atomic<u32> next{0};
};

void parallel_for_worker(void* user) {
    ParallelForShared& shared = *static_cast<ParallelForShared*>(user);
    for (;;) {
        const u32 b = shared.next.fetch_add(1, std::memory_order_relaxed);
        if (b >= shared.batches) return;
        const u32 begin = b * shared.batch;
        const u32 end = (shared.count - begin) < shared.batch ? shared.count : begin + shared.batch;
        shared.fn(begin, end, shared.user);
    }
}

}  // namespace

void jobs_init(i32 worker_count) {
    jobs_shutdown();
    if (worker_count < 0) worker_count = 0;
    if (worker_count > kMaxWorkers) worker_count = kMaxWorkers;
    JobSystem& s = job_system();
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.stopping = false;
    }
    for (i32 i = 0; i < worker_count; ++i) s.workers[i] = std::thread(worker_main, i + 1);
    s.worker_count.store(worker_count, std::memory_order_release);
    if (worker_count > 0) log_debug("jobs: %d worker thread(s)", worker_count);
}

void jobs_shutdown() {
    JobSystem& s = job_system();
    const i32 count = s.worker_count.load(std::memory_order_acquire);
    if (count == 0) return;
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.stopping = true;
    }
    s.work_cv.notify_all();
    for (i32 i = 0; i < count; ++i) {
        if (s.workers[i].joinable()) s.workers[i].join();
    }
    s.worker_count.store(0, std::memory_order_release);
}

i32 jobs_worker_count() { return job_system().worker_count.load(std::memory_order_acquire); }

i32 jobs_default_worker_count() {
    const unsigned hw = std::thread::hardware_concurrency();
    if (hw <= 1) return 0;
    const i32 n = static_cast<i32>(hw) - 1;
    return n < 1 ? 1 : (n > 2 ? 2 : n);
}

void jobs_submit(JobFn fn, void* user, JobCounter* counter) {
    if (!fn) return;
    JobSystem& s = job_system();
    if (counter) counter->pending.fetch_add(1, std::memory_order_relaxed);
    const Job job{fn, user, counter};
    if (s.worker_count.load(std::memory_order_acquire) == 0) {
        run_job(s, job);
        return;
    }
    {
        std::unique_lock<std::mutex> lock(s.mutex);
        if (s.count == kQueueCapacity) {
            lock.unlock();
            run_job(s, job);  // queue full: run inline rather than block
            return;
        }
        s.queue[(s.head + s.count) % kQueueCapacity] = job;
        ++s.count;
    }
    s.work_cv.notify_one();
    s.done_cv.notify_all();
}

void jobs_wait(JobCounter* counter) {
    if (!counter) return;
    JobSystem& s = job_system();
    while (counter->pending.load(std::memory_order_acquire) > 0) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(s.mutex);
            if (s.count == 0) {
                s.done_cv.wait(lock,
                               [&] { return counter->pending.load(std::memory_order_acquire) == 0 || s.count > 0; });
                continue;
            }
            job = pop_locked(s);
        }
        run_job(s, job);  // help while waiting
    }
}

void jobs_parallel_for(u32 count, u32 batch, ParallelForFn fn, void* user) {
    if (count == 0 || !fn) return;
    const i32 workers = jobs_worker_count();
    if (batch == 0) {
        batch = count / (static_cast<u32>(workers + 1) * 4u);
        if (batch == 0) batch = 1;
    }
    ParallelForShared shared;
    shared.fn = fn;
    shared.user = user;
    shared.count = count;
    shared.batch = batch;
    shared.batches = count / batch + (count % batch ? 1u : 0u);
    if (workers == 0 || shared.batches == 1) {
        parallel_for_worker(&shared);
        return;
    }
    JobCounter counter;
    const u32 helpers = shared.batches - 1 < static_cast<u32>(workers) ? shared.batches - 1 : static_cast<u32>(workers);
    for (u32 i = 0; i < helpers; ++i) jobs_submit(parallel_for_worker, &shared, &counter);
    parallel_for_worker(&shared);
    jobs_wait(&counter);
}

i32 jobs_thread_index() { return t_thread_index; }

}  // namespace grim
