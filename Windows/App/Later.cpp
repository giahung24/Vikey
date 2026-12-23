#include "Later.h"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace vikey { namespace later {

struct State {
    std::mutex mutex;
    std::condition_variable wake, idle;
    std::function<void()> jobs[JOBS];
    bool started = false, busy = false;
    bool any() const { for (const auto& j : jobs) if (j) return true; return false; }
};
static State& state() { static State* s = new State(); return *s; }   // never destroyed: the worker outlives main()

static void work() {
    State& s = state();
    std::unique_lock<std::mutex> lock(s.mutex);
    for (;;) {
        s.wake.wait(lock, [&] { return s.any(); });
        for (auto& j : s.jobs) {
            if (!j) continue;
            std::function<void()> now; now.swap(j);
            s.busy = true; lock.unlock();
            now();
            lock.lock(); s.busy = false;
        }
        if (!s.any()) s.idle.notify_all();
    }
}
void run(Job job, std::function<void()> f) {
    State& s = state();
    { std::lock_guard<std::mutex> g(s.mutex); s.jobs[job] = std::move(f); if (!s.started) { s.started = true; std::thread(work).detach(); } }
    s.wake.notify_one();
}
bool finish(unsigned ms) {
    State& s = state();
    std::unique_lock<std::mutex> lock(s.mutex);
    return s.idle.wait_for(lock, std::chrono::milliseconds(ms), [&] { return !s.busy && !s.any(); });
}

}}
