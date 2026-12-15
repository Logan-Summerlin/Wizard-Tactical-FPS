// Model-based tests for engine/core containers: random operation sequences
// run against a container and a simple std:: reference model side by side,
// comparing the full observable state after every step.
//
// The element type `Val` owns heap memory (a string longer than any small-
// string buffer) and counts live instances, so under ASan a use of a
// destroyed or moved-from element is reported and leaks/double destructions
// show up as a live-count mismatch. Operations deliberately pass references
// to the container's own elements (push_back(a[i]), append(own slice), ...)
// because the containers document that aliasing is safe.
//
// Every stream is seeded; CAPTURE prints the seed and the step on failure.
#include <doctest.h>

#include <algorithm>
#include <deque>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core_test_util.h"
#include "engine/core/containers.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

struct Val {
    static int live;
    std::string s;
    Val() : s("default-constructed-value-with-heap-storage") { ++live; }
    explicit Val(u32 v) : s("value-" + std::to_string(v) + "-with-heap-storage-xxxxxxxxxxxxxxxx") { ++live; }
    Val(const Val& o) : s(o.s) { ++live; }
    Val(Val&& o) noexcept : s(std::move(o.s)) { ++live; }
    Val& operator=(const Val& o) = default;
    Val& operator=(Val&& o) noexcept = default;
    ~Val() { --live; }
    bool operator==(const Val& o) const { return s == o.s; }
};
int Val::live = 0;

template <typename C>
bool same(const C& c, const std::vector<Val>& model) {
    if (c.size() != model.size()) return false;
    for (usize i = 0; i < model.size(); ++i) {
        if (!(c[i] == model[i])) return false;
    }
    return true;
}

}  // namespace

TEST_CASE("containers property: Array matches std::vector under random operations (with aliasing)") {
    for (u64 seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        Val::live = 0;
        {
            Rng rng(seed, 11);
            Array<Val> a;
            std::vector<Val> m;
            for (int step = 0; step < 3000; ++step) {
                CAPTURE(step);
                const u32 op = rng.next_below(16);
                CAPTURE(op);
                const Val v(rng.next_below(1000));
                const usize n = m.size();
                switch (op) {
                    case 0:
                        a.push_back(v);
                        m.push_back(v);
                        break;
                    case 1: {
                        const u32 x = rng.next_below(50) + 5000u;
                        a.emplace_back(x);
                        m.emplace_back(x);
                        break;
                    }
                    case 2:
                        if (n) {
                            a.pop_back();
                            m.pop_back();
                        }
                        break;
                    case 3: {
                        const usize at = rng.next_below(static_cast<u32>(n + 1));
                        a.insert(at, v);
                        m.insert(m.begin() + static_cast<std::ptrdiff_t>(at), v);
                        break;
                    }
                    case 4:
                        if (n) {
                            const usize at = rng.next_below(static_cast<u32>(n));
                            a.erase(at);
                            m.erase(m.begin() + static_cast<std::ptrdiff_t>(at));
                        }
                        break;
                    case 5:
                        if (n) {
                            const usize at = rng.next_below(static_cast<u32>(n));
                            a.erase_swap(at);
                            if (at != n - 1) m[at] = m.back();
                            m.pop_back();
                        }
                        break;
                    case 6: {
                        const usize to = rng.next_below(static_cast<u32>(n + 20));
                        a.resize(to);
                        m.resize(to);
                        break;
                    }
                    case 7: {
                        const usize to = rng.next_below(static_cast<u32>(n * 2 + 10));
                        // The fill value may be an element of the array itself.
                        if (n && rng.next_bool()) {
                            const usize src = rng.next_below(static_cast<u32>(n));
                            const Val fill = m[src];
                            a.resize(to, a[src]);
                            m.resize(to, fill);
                        } else {
                            a.resize(to, v);
                            m.resize(to, v);
                        }
                        break;
                    }
                    case 8:
                        if (rng.next_below(8) == 0) {
                            a.clear();
                            m.clear();
                        }
                        break;
                    case 9: a.reserve(rng.next_below(static_cast<u32>(n * 3 + 8))); break;
                    case 10: a.shrink_to_fit(); break;
                    case 11:
                        // push_back / insert of one of its own elements (may reallocate).
                        if (n) {
                            const usize src = rng.next_below(static_cast<u32>(n));
                            const Val copy = m[src];
                            if (rng.next_bool()) {
                                a.push_back(a[src]);
                                m.push_back(copy);
                            } else {
                                const usize at = rng.next_below(static_cast<u32>(n + 1));
                                a.insert(at, a[src]);
                                m.insert(m.begin() + static_cast<std::ptrdiff_t>(at), copy);
                            }
                        }
                        break;
                    case 12: {
                        // append a slice of itself (documented as safe).
                        if (n) {
                            const usize first = rng.next_below(static_cast<u32>(n));
                            const usize count = rng.next_below(static_cast<u32>(n - first + 1));
                            const std::vector<Val> slice(m.begin() + static_cast<std::ptrdiff_t>(first),
                                                         m.begin() + static_cast<std::ptrdiff_t>(first + count));
                            a.append(Span<const Val>(a.data() + first, count));
                            m.insert(m.end(), slice.begin(), slice.end());
                        }
                        break;
                    }
                    case 13: {
                        // append from outside.
                        const std::vector<Val> extra(rng.next_below(6), v);
                        a.append(Span<const Val>(extra.data(), extra.size()));
                        m.insert(m.end(), extra.begin(), extra.end());
                        break;
                    }
                    case 14: {
                        // copy_from: another array, or a slice of itself.
                        if (n && rng.next_bool()) {
                            const usize first = rng.next_below(static_cast<u32>(n));
                            const usize count = rng.next_below(static_cast<u32>(n - first + 1));
                            const std::vector<Val> slice(m.begin() + static_cast<std::ptrdiff_t>(first),
                                                         m.begin() + static_cast<std::ptrdiff_t>(first + count));
                            a.copy_from(Span<const Val>(a.data() + first, count));
                            m = slice;
                        } else {
                            Array<Val> other;
                            for (u32 k = 0, c = rng.next_below(12); k < c; ++k)
                                other.push_back(Val(rng.next_below(99)));
                            a.copy_from(other);
                            m.assign(other.begin(), other.end());
                        }
                        break;
                    }
                    default: {
                        // Move-assign through a temporary and back.
                        Array<Val> tmp = std::move(a);
                        // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
                        CHECK(a.empty());
                        a = std::move(tmp);
                        break;
                    }
                }
                REQUIRE(same(a, m));
                REQUIRE(a.capacity() >= a.size());
                REQUIRE(Val::live == static_cast<int>(a.size() + m.size()) + 1);  // + v
            }
            if (!m.empty()) {
                CHECK(a.find_index(m.back()) ==
                      static_cast<isize>(std::find(m.begin(), m.end(), m.back()) - m.begin()));
            }
            CHECK(a.find_index(Val(99999)) == -1);
        }
        CHECK(Val::live == 0);
    }
}

TEST_CASE("containers property: FixedArray matches a bounded std::vector") {
    Val::live = 0;
    {
        Rng rng(2718);
        FixedArray<Val, 12> a;
        std::vector<Val> m;
        for (int step = 0; step < 5000; ++step) {
            CAPTURE(step);
            const u32 op = rng.next_below(8);
            const Val v(rng.next_below(1000));
            const usize n = m.size();
            switch (op) {
                case 0:
                case 1: {
                    const bool ok = a.push_back(v);
                    CHECK(ok == (n < 12));
                    if (n < 12) m.push_back(v);
                    break;
                }
                case 2:
                    if (n) {
                        a.pop_back();
                        m.pop_back();
                    }
                    break;
                case 3:
                    if (n) {
                        const usize at = rng.next_below(static_cast<u32>(n));
                        a.erase(at);
                        m.erase(m.begin() + static_cast<std::ptrdiff_t>(at));
                    }
                    break;
                case 4:
                    if (n) {
                        const usize at = rng.next_below(static_cast<u32>(n));
                        a.erase_swap(at);
                        if (at != n - 1) m[at] = m.back();
                        m.pop_back();
                    }
                    break;
                case 5: {
                    FixedArray<Val, 12> copy(a);
                    REQUIRE(same(copy, m));
                    FixedArray<Val, 12> moved(std::move(copy));
                    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
                    CHECK(copy.empty());
                    a = moved;
                    break;
                }
                case 6:
                    if (rng.next_below(10) == 0) {
                        a.clear();
                        m.clear();
                    }
                    break;
                default:
                    if (n) {
                        const usize at = rng.next_below(static_cast<u32>(n));
                        CHECK(a.find_index(m[at]) ==
                              static_cast<isize>(std::find(m.begin(), m.end(), m[at]) - m.begin()));
                    }
                    break;
            }
            REQUIRE(same(a, m));
            REQUIRE(a.full() == (m.size() == 12));
            REQUIRE(Val::live == static_cast<int>(a.size() + m.size()) + 1);
        }
    }
    CHECK(Val::live == 0);
}

TEST_CASE("containers property: RingBuffer matches std::deque (FIFO, overwrite, aliasing)") {
    for (u64 seed = 1; seed <= 6; ++seed) {
        CAPTURE(seed);
        Val::live = 0;
        {
            Rng rng(seed, 13);
            RingBuffer<Val, 7> r;
            std::deque<Val> m;
            auto equal = [&] {
                if (r.size() != m.size()) return false;
                for (usize i = 0; i < m.size(); ++i) {
                    if (!(r[i] == m[i])) return false;
                }
                return true;
            };
            for (int step = 0; step < 4000; ++step) {
                CAPTURE(step);
                const Val v(rng.next_below(1000));
                const u32 op = rng.next_below(9);
                CAPTURE(op);
                switch (op) {
                    case 0:
                    case 1: {
                        const bool ok = r.push_back(v);
                        CHECK(ok == (m.size() < 7));
                        if (ok) m.push_back(v);
                        break;
                    }
                    case 2:
                        r.push_back_overwrite(v);
                        if (m.size() == 7) m.pop_front();
                        m.push_back(v);
                        break;
                    case 3: {
                        Val out(0);
                        const bool ok = r.pop_front(&out);
                        CHECK(ok == !m.empty());
                        if (ok) {
                            CHECK(out == m.front());
                            m.pop_front();
                        }
                        break;
                    }
                    case 4: {
                        Val out(0);
                        const bool ok = r.pop_back(&out);
                        CHECK(ok == !m.empty());
                        if (ok) {
                            CHECK(out == m.back());
                            m.pop_back();
                        }
                        break;
                    }
                    case 5:
                        // Re-push an element of the ring itself, including the
                        // oldest one, which push_back_overwrite drops first.
                        if (!m.empty()) {
                            const usize src = rng.next_bool() ? 0 : rng.next_below(static_cast<u32>(m.size()));
                            const Val copy = m[src];
                            r.push_back_overwrite(r[src]);
                            if (m.size() == 7) m.pop_front();
                            m.push_back(copy);
                        }
                        break;
                    case 6: {
                        RingBuffer<Val, 7> copy(r);
                        r = copy;
                        RingBuffer<Val, 7>& self = r;
                        r = self;  // self-assignment
                        break;
                    }
                    case 7:
                        if (rng.next_below(8) == 0) {
                            r.clear();
                            m.clear();
                        }
                        break;
                    default:
                        if (!m.empty()) {
                            CHECK(r.front() == m.front());
                            CHECK(r.back() == m.back());
                        }
                        break;
                }
                REQUIRE(equal());
                REQUIRE(r.full() == (m.size() == 7));
                REQUIRE(Val::live == static_cast<int>(r.size() + m.size()) + 1);
            }
        }
        CHECK(Val::live == 0);
    }
}

TEST_CASE("containers property: Pool matches a slot model (reuse, for_each, foreign pointers)") {
    Val::live = 0;
    {
        Rng rng(1618);
        Pool<Val> pool;
        REQUIRE(pool.init(70));                          // spans two live-bit words
        std::vector<std::pair<Val*, std::string>> live;  // pointer -> expected value
        for (int step = 0; step < 20000; ++step) {
            CAPTURE(step);
            const u32 op = rng.next_below(10);
            if (op < 5) {
                Val* p = pool.alloc(rng.next_below(100000));
                CHECK((p == nullptr) == (live.size() == 70));
                if (p) {
                    for (const auto& e : live) REQUIRE(e.first != p);
                    const u32 idx = pool.index_of(p);
                    REQUIRE(idx < 70u);
                    CHECK(pool.at(idx) == p);
                    live.emplace_back(p, p->s);
                }
            } else if (op < 9) {
                if (!live.empty()) {
                    const usize k = rng.next_below(static_cast<u32>(live.size()));
                    const u32 idx = pool.index_of(live[k].first);
                    pool.free(live[k].first);
                    CHECK(pool.at(idx) == nullptr);
                    CHECK_FALSE(pool.is_live(idx));
                    live[k] = live.back();
                    live.pop_back();
                }
            } else {
                // for_each visits exactly the live objects, once each, in slot order.
                std::vector<Val*> seen;
                pool.for_each([&](Val& v) { seen.push_back(&v); });
                REQUIRE(seen.size() == live.size());
                for (usize i = 1; i < seen.size(); ++i) CHECK(seen[i - 1] < seen[i]);
                for (const auto& e : live) CHECK(std::find(seen.begin(), seen.end(), e.first) != seen.end());
                // Freeing every other object during iteration is allowed.
                if (rng.next_below(4) == 0) {
                    bool flip = false;
                    pool.for_each([&](Val& v) {
                        flip = !flip;
                        if (!flip) return;
                        for (usize k = 0; k < live.size(); ++k) {
                            if (live[k].first == &v) {
                                live[k] = live.back();
                                live.pop_back();
                                break;
                            }
                        }
                        pool.free(&v);
                    });
                }
            }
            REQUIRE(pool.live_count() == live.size());
            REQUIRE(pool.full() == (live.size() == 70));
            // Objects never move and keep their values.
            for (const auto& e : live) REQUIRE(e.first->s == e.second);
            REQUIRE(Val::live == static_cast<int>(live.size()));
        }
        // Foreign and stale pointers are rejected with an assertion, not freed.
        grim_test::AssertCapture asserts;
        grim_test::LogCapture log;
        Val outside(1);
        const u32 before = pool.live_count();
        // NOLINTNEXTLINE(clang-analyzer-unix.Malloc): Pool::free, not libc free (Clang 18 matches by name); negative test
        pool.free(&outside);
        CHECK(asserts.failures() == 1);
        if (live.size() < 70) {
            Val* p = pool.alloc(5u);
            REQUIRE(p);
            pool.free(p);
            pool.free(p);  // double free
            CHECK(asserts.failures() == 2);
        }
        CHECK(pool.live_count() == before);
        pool.shutdown();
    }
    CHECK(Val::live == 0);
}

TEST_CASE("containers property: HandleMap matches a model and never resurrects stale handles") {
    Val::live = 0;
    {
        Rng rng(4711);
        HandleMap<Val> map;
        REQUIRE(map.init(40));
        std::vector<std::pair<Handle, std::string>> live;
        std::vector<Handle> dead;
        std::set<std::pair<u32, u32>> issued;  // every (index, generation) handed out
        for (int step = 0; step < 30000; ++step) {
            CAPTURE(step);
            const u32 op = rng.next_below(10);
            if (op < 5) {
                const Handle h = map.add(Val(rng.next_below(100000)));
                CHECK(h.is_valid() == (live.size() < 40));
                if (h.is_valid()) {
                    REQUIRE(issued.insert({h.index, h.generation}).second);  // never reissued
                    REQUIRE(h.generation <= kHandleGenerationMask);
                    live.emplace_back(h, map.get(h)->s);
                    CHECK(map.handle_at(h.index) == h);
                    CHECK(unpack_handle32(pack_handle32(h)) == h);
                }
            } else if (op < 9) {
                if (!live.empty()) {
                    const usize k = rng.next_below(static_cast<u32>(live.size()));
                    CHECK(map.remove(live[k].first));
                    CHECK_FALSE(map.remove(live[k].first));
                    CHECK_FALSE(map.handle_at(live[k].first.index).is_valid());
                    dead.push_back(live[k].first);
                    live[k] = live.back();
                    live.pop_back();
                }
            } else {
                std::vector<Handle> seen;
                map.for_each([&](Handle h, Val& v) {
                    seen.push_back(h);
                    CHECK(map.get(h) == &v);
                });
                REQUIRE(seen.size() == live.size());
                for (const auto& e : live) CHECK(std::find(seen.begin(), seen.end(), e.first) != seen.end());
            }
            REQUIRE(map.size() == live.size());
            REQUIRE(map.full() == (live.size() == 40));
            for (const auto& e : live) {
                REQUIRE(map.valid(e.first));
                REQUIRE(map.get(e.first)->s == e.second);
            }
            // Stale handles stay dead even after their slot was reused.
            for (usize i = 0; i < 8 && !dead.empty(); ++i) {
                const Handle h = dead[rng.next_below(static_cast<u32>(dead.size()))];
                REQUIRE_FALSE(map.valid(h));
                REQUIRE(map.get(h) == nullptr);
            }
            // Garbage handles are rejected without touching memory out of range.
            const Handle junk{rng.next_below(100), rng.next_below(4) == 0 ? 0u : rng.next_u32()};
            if (map.valid(junk)) {
                bool known = false;
                for (const auto& e : live) known = known || e.first == junk;
                CHECK(known);
            }
            REQUIRE(Val::live == static_cast<int>(live.size()));
        }
        map.shutdown();
    }
    CHECK(Val::live == 0);
}

TEST_CASE("containers property: HashMap with string values matches std::unordered_map") {
    Val::live = 0;
    {
        Rng rng(99, 3);
        HashMap<u32, Val> map;
        std::unordered_map<u32, Val> m;
        for (int step = 0; step < 30000; ++step) {
            CAPTURE(step);
            const u32 key = rng.next_below(300);
            const Val v(rng.next_below(100000));
            switch (rng.next_below(8)) {
                case 0:
                case 1: CHECK(map.insert(key, v) == m.emplace(key, v).second); break;
                case 2:
                    map.insert_or_assign(key, v);
                    m.insert_or_assign(key, v);
                    break;
                case 3: {
                    Val& got = map.get_or_insert(key);
                    auto it = m.find(key);
                    if (it == m.end()) {
                        CHECK(got == Val());
                        m.emplace(key, Val());
                    } else {
                        CHECK(got == it->second);
                    }
                    break;
                }
                case 4:
                case 5: CHECK(map.remove(key) == (m.erase(key) == 1)); break;
                case 6:
                    // Remove a random subset while iterating.
                    if (rng.next_below(20) == 0) {
                        std::vector<u32> doomed;
                        for (auto kv : map) {
                            if (kv.key % 3u == static_cast<u32>(step) % 3u) doomed.push_back(kv.key);
                        }
                        for (auto kv : map) {
                            if (kv.key % 3u == static_cast<u32>(step) % 3u) map.remove(kv.key);
                        }
                        for (u32 k : doomed) m.erase(k);
                    }
                    break;
                default:
                    if (rng.next_below(50) == 0) {
                        HashMap<u32, Val> copy;
                        copy.copy_from(map);
                        map.clear();
                        CHECK(map.empty());
                        map = std::move(copy);
                    }
                    break;
            }
            REQUIRE(map.size() == m.size());
            const Val* found = map.find(key);
            auto it = m.find(key);
            REQUIRE((found != nullptr) == (it != m.end()));
            if (found) REQUIRE(*found == it->second);
        }
        usize n = 0;
        for (auto kv : map) {
            REQUIRE(m.count(kv.key) == 1);
            CHECK(kv.value == m.at(kv.key));
            ++n;
        }
        CHECK(n == m.size());
    }
    CHECK(Val::live == 0);
}

TEST_CASE("containers property: BitArray matches std::vector<bool>") {
    for (u64 seed = 1; seed <= 6; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 17);
        BitArray a;
        BitArray b;
        std::vector<bool> m, mb;
        auto check_all = [&] {
            REQUIRE(a.size() == m.size());
            usize count = 0;
            for (usize i = 0; i < m.size(); ++i) {
                REQUIRE(a.test(i) == m[i]);
                count += m[i] ? 1u : 0u;
            }
            REQUIRE(a.count_set() == count);
            REQUIRE(a.any() == (count > 0));
            REQUIRE(a.none() == (count == 0));
            // Tail bits beyond size() stay clear.
            const usize words = a.word_count();
            REQUIRE(words == (m.size() + 63) / 64);
            if (m.size() % 64) REQUIRE((a.words()[words - 1] >> (m.size() % 64)) == 0u);
        };
        auto ref_find = [&](usize start, bool value) {
            for (usize i = start; i < m.size(); ++i) {
                if (m[i] == value) return i;
            }
            return BitArray::kNotFound;
        };
        for (int step = 0; step < 4000; ++step) {
            CAPTURE(step);
            const usize n = m.size();
            const u32 op = rng.next_below(12);
            const usize i = n ? rng.next_below(static_cast<u32>(n)) : 0;
            switch (op) {
                case 0: {
                    const usize to = rng.next_below(300);
                    a.resize(to);
                    m.resize(to, false);
                    break;
                }
                case 1:
                    if (n) {
                        a.set(i);
                        m[i] = true;
                    }
                    break;
                case 2:
                    if (n) {
                        a.clear(i);
                        m[i] = false;
                    }
                    break;
                case 3:
                    if (n) {
                        a.toggle(i);
                        m[i] = !m[i];
                    }
                    break;
                case 4:
                    if (n) {
                        const bool v = rng.next_bool();
                        a.assign(i, v);
                        m[i] = v;
                    }
                    break;
                case 5:
                    if (rng.next_below(10) == 0) {
                        a.set_all();
                        m.assign(n, true);
                    }
                    break;
                case 6:
                    if (rng.next_below(10) == 0) {
                        a.clear_all();
                        m.assign(n, false);
                    }
                    break;
                case 7:
                case 8: {
                    const usize start = rng.next_below(static_cast<u32>(n + 70));
                    CHECK(a.find_first_set(start) == ref_find(start, true));
                    CHECK(a.find_first_clear(start) == ref_find(start, false));
                    break;
                }
                case 9:
                case 10: {
                    // Bitwise ops with a random array of the same size.
                    b.resize(0);
                    b.resize(n);
                    mb.assign(n, false);
                    for (usize k = 0; k < n; ++k) {
                        if (rng.next_below(3) == 0) {
                            b.set(k);
                            mb[k] = true;
                        }
                    }
                    if (op == 9) {
                        a.or_with(b);
                        for (usize k = 0; k < n; ++k) m[k] = m[k] || mb[k];
                    } else {
                        a.and_with(b);
                        for (usize k = 0; k < n; ++k) m[k] = m[k] && mb[k];
                    }
                    break;
                }
                default: {
                    BitArray copy;
                    copy.copy_from(a);
                    a = std::move(copy);
                    break;
                }
            }
            check_all();
        }
    }
}

TEST_CASE("containers property: FixedString matches a truncating std::string model") {
    Rng rng(5);
    FixedString<16> s;
    std::string m;
    auto random_text = [&] {
        std::string t;
        for (u32 k = 0, len = rng.next_below(22); k < len; ++k) t += static_cast<char>('a' + rng.next_below(26));
        return t;
    };
    for (int step = 0; step < 20000; ++step) {
        CAPTURE(step);
        const std::string t = random_text();
        const u32 op = rng.next_below(7);
        CAPTURE(op);
        CAPTURE(m);
        switch (op) {
            case 0: {
                const bool ok = s.assign(t);
                m = t.substr(0, 15);
                CHECK(ok == (t.size() <= 15));
                break;
            }
            case 1: {
                const bool ok = s.append(t);
                CHECK(ok == (m.size() + t.size() <= 15));
                m = (m + t).substr(0, 15);
                break;
            }
            case 2: {
                const bool ok = s.append_char('#');
                CHECK(ok == (m.size() < 15));
                if (m.size() < 15) m += '#';
                break;
            }
            case 3: {
                const u32 a = rng.next_u32();
                const std::string full = t + std::to_string(a);
                const bool ok = s.format("%s%u", t.c_str(), a);
                CHECK(ok == (full.size() <= 15));
                m = full.substr(0, 15);
                break;
            }
            case 4: {
                const bool ok = s.append_format("%s", t.c_str());
                CHECK(ok == (m.size() + t.size() <= 15));
                m = (m + t).substr(0, 15);
                break;
            }
            case 5: {
                const usize to = rng.next_below(20);
                s.truncate(to);
                if (to < m.size()) m.resize(to);
                break;
            }
            default: {
                // Assign from a slice of itself.
                if (!m.empty()) {
                    const usize first = rng.next_below(static_cast<u32>(m.size()));
                    s.assign(s.view().substr(first));
                    m = m.substr(first);
                }
                break;
            }
        }
        REQUIRE(s.view() == m);
        REQUIRE(s.size() == m.size());
        REQUIRE(std::string(s.c_str()) == m);  // NUL-terminated at size()
    }
}
