// [2026-12-02] ctls::concurrency_map<K, V> 테스트
// - 복사/이동 금지
// - try_emplace / emplace : 키가 있으면 failed("key already exists"), 인자 전달(lvalue
// 복사, rvalue 이동)
// - try_emplace 는 실패해도 인자를 이동하지 않음 (std::map::try_emplace 보장)
// - get : 복사본 반환, 없으면 failed("key not found")
// - keys / entries : 락 걸고 복사한 스냅샷 (키 순서)
// - get / entries 는 V 가 복사 가능할 때만, keys 는 K 가 복사 가능할 때만 호출 가능
#include <atomic>      // std::atomic
#include <cstddef>     // std::size_t
#include <memory>      // std::unique_ptr, std::make_unique
#include <string>      // std::string
#include <thread>      // std::jthread
#include <type_traits> // std::is_*_v
#include <utility>     // std::move, std::pair
#include <vector>      // std::vector

#include <ctls/container/concurrency_map.hpp>
#include <gtest/gtest.h>

namespace {
    using str_map = ctls::concurrency_map<int, std::string>;
    using ptr_map = ctls::concurrency_map<int, std::unique_ptr<int>>;

    // 멤버 함수를 부를 수 있는지 (requires 제약 확인용)
    template <class M>
    concept can_get = requires(const M& m) { m.get(1); };
    template <class M>
    concept can_keys = requires(const M& m) { m.keys(); };
    template <class M>
    concept can_entries = requires(const M& m) { m.entries(); };
    template <class M, class... A>
    concept can_try_emplace =
        requires(M& m, A&&... a) { m.try_emplace(std::forward<A>(a)...); };

    template <class M>
    concept can_clear = requires(M& m) { m.clear(); };
    template <class M>
    concept can_clear_const = requires(const M& m) { m.clear(); };

} // namespace

// ==================== 컴파일 단계 확인 ====================

// 복사/이동 금지 (mutex 를 가지고 있음)
static_assert(!std::is_copy_constructible_v<str_map>);
static_assert(!std::is_copy_assignable_v<str_map>);
static_assert(!std::is_move_constructible_v<str_map>);
static_assert(!std::is_move_assignable_v<str_map>);
static_assert(std::is_default_constructible_v<str_map>);

// V 가 복사 가능하면 전부 호출 가능
static_assert(can_get<str_map>);
static_assert(can_keys<str_map>);
static_assert(can_entries<str_map>);

// V 가 move-only 면 get / entries 는 막히고 keys 는 됨 (클래스 자체는 만들 수 있음)
static_assert(!can_get<ptr_map>);
static_assert(can_keys<ptr_map>);
static_assert(!can_entries<ptr_map>);

// clear 는 V 가 move-only 여도 호출 가능, const 에서는 불가
static_assert(can_clear<str_map>);
static_assert(can_clear<ptr_map>);
static_assert(!can_clear_const<str_map>);
static_assert(std::is_same_v<decltype(std::declval<str_map&>().clear()), void>);

// key 는 값으로 받으므로 lvalue / rvalue 모두 가능
static_assert(can_try_emplace<str_map, int&, const char*>);
static_assert(can_try_emplace<str_map, const int&, const char*>);
static_assert(can_try_emplace<str_map, int, int, char>);

// get 은 복사본 (result<V>) 반환
static_assert(std::is_same_v<
              decltype(std::declval<const str_map&>().get(1)),
              ctls::result<std::string>>);
static_assert(std::is_same_v<
              decltype(std::declval<const str_map&>().entries()),
              std::vector<std::pair<int, std::string>>>);

// ==================== try_emplace ====================

TEST(ConcurrencyMap, TryEmplaceLvalueCopies) {
    str_map m;
    const std::string s = "a";
    ASSERT_TRUE(m.try_emplace(1, s));
    EXPECT_EQ(s, "a"); // 원본 그대로
    auto r = m.get(1);
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, "a");
}

TEST(ConcurrencyMap, TryEmplaceForwardsMultipleArgs) {
    str_map m;
    ASSERT_TRUE(m.try_emplace(2, 3, 'x')); // std::string(3, 'x')
    EXPECT_EQ(*m.get(2), "xxx");
}

TEST(ConcurrencyMap, TryEmplaceLvalueKey) {
    str_map m;
    int k = 3;
    ASSERT_TRUE(m.try_emplace(k, "c"));
    EXPECT_EQ(*m.get(3), "c");
}

TEST(ConcurrencyMap, TryEmplaceDuplicateFails) {
    str_map m;
    ASSERT_TRUE(m.try_emplace(1, "first"));

    auto r = m.try_emplace(1, "second");
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, "key already exists");
    EXPECT_EQ(*m.get(1), "first"); // 값은 바뀌지 않음
}

TEST(ConcurrencyMap, TryEmplaceMoveOnly) {
    ptr_map m;
    ASSERT_TRUE(m.try_emplace(1, std::make_unique<int>(7)));
    ASSERT_NE(m.raw().at(1), nullptr);
    EXPECT_EQ(*m.raw().at(1), 7);
}

TEST(ConcurrencyMap, TryEmplaceDoesNotMoveOnFailure) {
    // std::map::try_emplace 는 키가 있으면 인자를 건드리지 않음
    ptr_map m;
    ASSERT_TRUE(m.try_emplace(1, std::make_unique<int>(1)));

    auto p = std::make_unique<int>(2);
    ASSERT_FALSE(m.try_emplace(1, std::move(p)));
    ASSERT_NE(p, nullptr); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(*p, 2);
}

// ==================== emplace ====================

TEST(ConcurrencyMap, EmplaceLvalueCopies) {
    str_map m;
    const std::string s = "a";
    ASSERT_TRUE(m.emplace(1, s));
    EXPECT_EQ(s, "a");
    EXPECT_EQ(*m.get(1), "a");
}

TEST(ConcurrencyMap, EmplaceForwardsMultipleArgs) {
    // piecewise_construct 로 value 인자만 따로 전달
    str_map m;
    ASSERT_TRUE(m.emplace(2, 3, 'x'));
    EXPECT_EQ(*m.get(2), "xxx");
}

TEST(ConcurrencyMap, EmplaceDuplicateFails) {
    str_map m;
    ASSERT_TRUE(m.emplace(1, "first"));

    auto r = m.emplace(1, "second");
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, "key already exists");
    EXPECT_EQ(*m.get(1), "first");
}

TEST(ConcurrencyMap, EmplaceMoveOnly) {
    ptr_map m;
    ASSERT_TRUE(m.emplace(1, std::make_unique<int>(7)));
    EXPECT_EQ(*m.raw().at(1), 7);
}

// ==================== get ====================

TEST(ConcurrencyMap, GetMissingKeyFails) {
    str_map m;
    auto r = m.get(9);
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, "key not found");
}

TEST(ConcurrencyMap, GetReturnsCopy) {
    str_map m;
    ASSERT_TRUE(m.try_emplace(1, "a"));

    auto r = m.get(1);
    ASSERT_TRUE(r);
    *r = "changed"; // 복사본만 바뀜
    EXPECT_EQ(*m.get(1), "a");
}

TEST(ConcurrencyMap, GetOnConstRef) {
    str_map m;
    ASSERT_TRUE(m.try_emplace(1, "a"));
    const str_map& cm = m;
    EXPECT_EQ(*cm.get(1), "a");
}

// ==================== keys / entries ====================

TEST(ConcurrencyMap, EmptySnapshots) {
    str_map m;
    EXPECT_TRUE(m.keys().empty());
    EXPECT_TRUE(m.entries().empty());
}

TEST(ConcurrencyMap, KeysAreSorted) {
    str_map m;
    ASSERT_TRUE(m.try_emplace(3, "c"));
    ASSERT_TRUE(m.try_emplace(1, "a"));
    ASSERT_TRUE(m.try_emplace(2, "b"));
    EXPECT_EQ(m.keys(), (std::vector<int>{1, 2, 3}));
}

TEST(ConcurrencyMap, KeysWithMoveOnlyValue) {
    ptr_map m;
    ASSERT_TRUE(m.try_emplace(2, std::make_unique<int>(2)));
    ASSERT_TRUE(m.try_emplace(1, std::make_unique<int>(1)));
    EXPECT_EQ(m.keys(), (std::vector<int>{1, 2}));
}

TEST(ConcurrencyMap, EntriesAreSortedPairs) {
    str_map m;
    ASSERT_TRUE(m.try_emplace(2, "b"));
    ASSERT_TRUE(m.try_emplace(1, "a"));
    const std::vector<std::pair<int, std::string>> expected{{1, "a"}, {2, "b"}};
    EXPECT_EQ(m.entries(), expected);
}

TEST(ConcurrencyMap, EntriesAreIndependentCopy) {
    str_map m;
    ASSERT_TRUE(m.try_emplace(1, "a"));

    auto snap = m.entries();
    snap[0].second = "zz";              // 복사본 수정
    ASSERT_TRUE(m.try_emplace(2, "b")); // 원본에 추가

    EXPECT_EQ(*m.get(1), "a");
    EXPECT_EQ(snap.size(), 1U);
}

// ==================== raw ====================

TEST(ConcurrencyMap, RawSharesStorage) {
    str_map m;
    m.raw()[5] = "raw";
    EXPECT_EQ(*m.get(5), "raw");
    ASSERT_FALSE(m.try_emplace(5, "dup"));
}

// ==================== 동시성 ====================
// ThreadSanitizer 없이 돌리면 데이터 경합을 증명하진 못함. 크래시/결과 불일치만 확인

TEST(ConcurrencyMap, ConcurrentDistinctKeys) {
    constexpr int threads = 8;
    constexpr int per_thread = 1000;

    str_map m;
    std::atomic<int> failures{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&, t] {
                for (int i = 0; i < per_thread; ++i) {
                    if (!m.try_emplace(t * per_thread + i, "v")) {
                        ++failures;
                    }
                }
            });
        }
    } // join

    EXPECT_EQ(failures.load(), 0);
    EXPECT_EQ(m.keys().size(), static_cast<std::size_t>(threads * per_thread));
}

TEST(ConcurrencyMap, ConcurrentSameKeyOnlyOneWins) {
    constexpr int threads = 8;
    constexpr int keys = 500;

    str_map m;
    std::atomic<int> successes{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&, t] {
                for (int k = 0; k < keys; ++k) {
                    if (m.emplace(k, std::to_string(t))) {
                        ++successes;
                    }
                }
            });
        }
    }

    // 키마다 정확히 한 스레드만 성공
    EXPECT_EQ(successes.load(), keys);
    EXPECT_EQ(m.keys().size(), static_cast<std::size_t>(keys));
}

TEST(ConcurrencyMap, SnapshotsWhileWriting) {
    constexpr int total = 5000;

    str_map m;
    std::atomic<bool> monotonic{true};
    std::atomic<bool> sorted{true};
    {
        std::jthread writer{[&] {
            for (int i = 0; i < total; ++i) {
                (void)m.try_emplace(i, "v");
            }
        }};
        std::jthread reader{[&] {
            std::size_t last = 0;
            for (int i = 0; i < 200; ++i) {
                const auto ks = m.keys();
                const auto es = m.entries();
                if (ks.size() < last) {
                    monotonic = false; // 지운 적이 없으니 크기가 줄면 안 됨
                }
                last = ks.size();
                for (std::size_t j = 1; j < es.size(); ++j) {
                    if (es[j - 1].first >= es[j].first) {
                        sorted = false;
                    }
                }
            }
        }};
    }

    EXPECT_TRUE(monotonic.load());
    EXPECT_TRUE(sorted.load());
    EXPECT_EQ(m.keys().size(), static_cast<std::size_t>(total));
}

// ==================== clear ====================

TEST(ConcurrencyMap, ClearEmptiesMap) {
    str_map m;
    ASSERT_TRUE(m.try_emplace(1, "a"));
    ASSERT_TRUE(m.try_emplace(2, "b"));

    m.clear();

    EXPECT_TRUE(m.keys().empty());
    EXPECT_TRUE(m.entries().empty());
    EXPECT_TRUE(m.raw().empty());
    EXPECT_FALSE(m.get(1));
}

TEST(ConcurrencyMap, ClearOnEmpty) {
    str_map m;
    m.clear();
    m.clear(); // 두 번 불러도 문제없음
    EXPECT_TRUE(m.keys().empty());
}

TEST(ConcurrencyMap, ClearThenReinsertSameKey) {
    str_map m;
    ASSERT_TRUE(m.try_emplace(1, "old"));
    ASSERT_FALSE(m.try_emplace(1, "dup")); // 지우기 전에는 중복

    m.clear();

    ASSERT_TRUE(m.try_emplace(1, "new")); // 지운 뒤에는 다시 넣을 수 있음
    ASSERT_TRUE(m.emplace(2, "b"));
    EXPECT_EQ(*m.get(1), "new");
    EXPECT_EQ(m.keys(), (std::vector<int>{1, 2}));
}

TEST(ConcurrencyMap, ClearDestroysValues) {
    // 맵이 가진 shared_ptr 가 해제되면 use_count 가 1 로 돌아옴
    ctls::concurrency_map<int, std::shared_ptr<int>> m;
    auto p = std::make_shared<int>(7);
    ASSERT_TRUE(m.try_emplace(1, p));
    ASSERT_TRUE(m.try_emplace(2, p));
    ASSERT_EQ(p.use_count(), 3);

    m.clear();

    EXPECT_EQ(p.use_count(), 1);
}

TEST(ConcurrencyMap, ClearMoveOnly) {
    ptr_map m;
    ASSERT_TRUE(m.try_emplace(1, std::make_unique<int>(1)));
    ASSERT_TRUE(m.try_emplace(2, std::make_unique<int>(2)));

    m.clear();

    EXPECT_TRUE(m.keys().empty());
    ASSERT_TRUE(m.try_emplace(1, std::make_unique<int>(10)));
    EXPECT_EQ(*m.raw().at(1), 10);
}

TEST(ConcurrencyMap, ConcurrentClearWhileWriting) {
    // 쓰는 스레드와 지우는 스레드가 동시에 돌아도 크래시 없이 정렬 상태 유지
    constexpr int threads = 4;
    constexpr int per_thread = 2000;

    str_map m;
    std::atomic<bool> done{false};
    std::atomic<bool> sorted{true};
    std::atomic<int> clears{0};
    {
        std::vector<std::jthread> writers;
        for (int t = 0; t < threads; ++t) {
            writers.emplace_back([&, t] {
                for (int i = 0; i < per_thread; ++i) {
                    (void)m.try_emplace(t * per_thread + i, "v");
                }
            });
        }
        std::jthread clearer{[&] {
            while (!done.load()) {
                m.clear();
                ++clears;
                std::this_thread::yield();
            }
        }};
        std::jthread reader{[&] {
            while (!done.load()) {
                const auto es = m.entries();
                for (std::size_t j = 1; j < es.size(); ++j) {
                    if (es[j - 1].first >= es[j].first) {
                        sorted = false;
                    }
                }
            }
        }};

        for (auto& w : writers) {
            w.join();
        }
        done = true;
    } // clearer / reader join

    EXPECT_TRUE(sorted.load());
    EXPECT_GT(clears.load(), 0);
    EXPECT_LE(m.keys().size(), static_cast<std::size_t>(threads * per_thread));

    m.clear();
    EXPECT_TRUE(m.keys().empty());
}