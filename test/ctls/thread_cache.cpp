// [2026-12-10] ctls::thread_cache<RES, PARAM> 테스트
// - 생성자에서 fn(param) 을 한 번 바로 실행해서 첫 값을 채움
// - wait 주기로 갱신 스레드가 fn(최신 param) 을 다시 실행
// - set_param : param 을 바꾸고 바로 다시 계산 (돌아오면 새 결과가 저장돼 있음)
// - get : 마지막 결과. fn 이 도는 중에도 기다리지 않고 이전 값을 돌려줌
// - fn 은 _fn_mutex 로 한 번에 하나만 실행됨 -> 옛 param 결과가 새 결과를 덮지 않음
// - fn 안에서 get() 은 가능 (set_param 은 데드락이라 테스트하지 않음)
// - 갱신 스레드에서 fn 이 예외를 던지면 그 스레드가 끝나고 갱신이 멈춤
// - set_param 에서 fn 이 예외를 던지면 호출한 쪽으로 나가고 값은 그대로
#include <gtest/gtest.h>

#include <ctls/thread/thread_cache.hpp>
#include <ctls/thread/thread_manager.hpp>

#include <atomic>      // std::atomic
#include <chrono>      // std::chrono::steady_clock, std::chrono::milliseconds, std::chrono::hours
#include <cstddef>     // std::size_t
#include <functional>  // std::function
#include <optional>    // std::optional, std::nullopt
#include <stdexcept>   // std::runtime_error
#include <string>      // std::string
#include <thread>      // std::jthread, std::this_thread::sleep_for
#include <type_traits> // std::is_*_v, std::is_same_v
#include <utility>     // std::declval
#include <vector>      // std::vector

namespace {
    using namespace std::chrono_literals;

    using clock = std::chrono::steady_clock;
    using int_cache = ctls::thread_cache<int, int>;
    using str_cache = ctls::thread_cache<std::size_t, std::string>;

    // 갱신 스레드가 돌지 않게 할 때 쓰는 긴 주기
    constexpr auto no_update = std::chrono::hours{1};

    // pred 가 참이 될 때까지 최대 timeout 동안 기다림
    template <class P> bool eventually(P pred, clock::duration timeout = 3s) {
        const auto until = clock::now() + timeout;
        while (clock::now() < until) {
            if (pred()) {
                return true;
            }
            std::this_thread::sleep_for(1ms);
        }
        return pred();
    }

    std::optional<std::size_t> len(const std::optional<std::string>& s) {
        if (!s) {
            return std::nullopt;
        }
        return s->size();
    }

    // set_param 에 넘길 수 있는지
    template <class C, class A>
    concept can_set_param = requires(C& c, A&& a) { c.set_param(std::forward<A>(a)); };
} // namespace

// ==================== 컴파일 단계 확인 ====================

// 복사/이동 금지 (mutex, 스레드 id 를 가지고 있음)
static_assert(!std::is_default_constructible_v<int_cache>);
static_assert(!std::is_copy_constructible_v<int_cache>);
static_assert(!std::is_copy_assignable_v<int_cache>);
static_assert(!std::is_move_constructible_v<int_cache>);
static_assert(!std::is_move_assignable_v<int_cache>);

// get / get_last_queried_at 은 const 에서 호출 가능
static_assert(std::is_same_v<decltype(std::declval<const int_cache&>().get()), std::optional<int>>);
static_assert(std::is_same_v<
              decltype(std::declval<const int_cache&>().get_last_queried_at()), clock::time_point>);

// set_param : PARAM / optional<PARAM> 의 lvalue, rvalue, nullopt 모두 받음
static_assert(can_set_param<str_cache, std::string&>);
static_assert(can_set_param<str_cache, const std::string&>);
static_assert(can_set_param<str_cache, std::optional<std::string>&>);
static_assert(can_set_param<str_cache, std::optional<std::string>>);
static_assert(can_set_param<str_cache, std::nullopt_t>);
static_assert(can_set_param<str_cache, const char*>);

// 생성자 : lvalue fn / optional param, wait 생략
static_assert(std::is_constructible_v<
              str_cache,
              ctls::thread_manager&,
              std::function<std::optional<std::size_t>(std::optional<std::string>)>&,
              std::optional<std::string>&>);
static_assert(std::is_constructible_v<
              str_cache, ctls::thread_manager&, decltype(&len), std::string, std::chrono::milliseconds>);

// ==================== 생성 ====================

TEST(ThreadCache, InitialValueComputedInConstructor) {
    ctls::thread_manager tm;
    std::atomic<int> calls{0};
    int_cache c{tm,
                [&calls](std::optional<int> p) -> std::optional<int> {
                    ++calls;
                    return *p * 10;
                },
                3,
                no_update};

    // 생성자가 돌아오면 이미 값이 있음
    EXPECT_EQ(c.get(), 30);
    EXPECT_EQ(calls.load(), 1);
}

TEST(ThreadCache, LvalueParamAndFn) {
    ctls::thread_manager tm;
    const std::string name(100, 'x');
    const std::function<std::optional<std::size_t>(std::optional<std::string>)> fn = len;
    str_cache c{tm, fn, name, no_update};

    EXPECT_EQ(c.get(), 100U);
    EXPECT_EQ(name.size(), 100U); // 원본은 그대로
}

TEST(ThreadCache, NulloptParam) {
    ctls::thread_manager tm;
    str_cache c{tm, len, std::nullopt, no_update};
    EXPECT_FALSE(c.get().has_value());
}

TEST(ThreadCache, FnReturnsNullopt) {
    ctls::thread_manager tm;
    int_cache c{tm, [](std::optional<int>) -> std::optional<int> { return std::nullopt; }, 1, no_update};
    EXPECT_FALSE(c.get().has_value());
}

TEST(ThreadCache, DefaultWaitCompiles) {
    // wait 를 생략하면 1초 -> 테스트 시간 안에는 갱신 스레드가 fn 을 부르지 않음
    ctls::thread_manager tm;
    std::atomic<int> calls{0};
    {
        int_cache c{tm,
                    [&calls](std::optional<int> p) -> std::optional<int> {
                        ++calls;
                        return p;
                    },
                    1};
        EXPECT_EQ(c.get(), 1);
    }
    EXPECT_EQ(calls.load(), 1);
}

TEST(ThreadCache, ConstructorExceptionPropagates) {
    // 첫 계산에서 예외 -> 생성 실패. 스레드는 아직 시작 전
    ctls::thread_manager tm;
    const auto make = [&tm] {
        int_cache c{tm,
                    [](std::optional<int>) -> std::optional<int> { throw std::runtime_error{"boom"}; },
                    1,
                    1ms};
    };
    EXPECT_THROW(make(), std::runtime_error);
}

// ==================== set_param ====================

TEST(ThreadCache, SetParamRecomputesImmediately) {
    ctls::thread_manager tm;
    str_cache c{tm, len, std::string{"abc"}, no_update};
    ASSERT_EQ(c.get(), 3U);

    c.set_param(std::string{"abcdefg"});
    EXPECT_EQ(c.get(), 7U); // 돌아오면 이미 새 값
}

TEST(ThreadCache, SetParamLvalue) {
    ctls::thread_manager tm;
    str_cache c{tm, len, std::string{"a"}, no_update};

    std::string s = "hello";
    c.set_param(s);
    EXPECT_EQ(c.get(), 5U);
    EXPECT_EQ(s, "hello");

    std::optional<std::string> o = std::string{"hi"};
    c.set_param(o);
    EXPECT_EQ(c.get(), 2U);
}

TEST(ThreadCache, SetParamNullopt) {
    ctls::thread_manager tm;
    str_cache c{tm, len, std::string{"abc"}, no_update};
    c.set_param(std::nullopt);
    EXPECT_FALSE(c.get().has_value());
}

TEST(ThreadCache, SetParamUpdatesLastQueriedAt) {
    ctls::thread_manager tm;
    const auto before_ctor = clock::now();
    str_cache c{tm, len, std::string{"a"}, no_update};
    const auto t0 = c.get_last_queried_at();
    EXPECT_GE(t0, before_ctor);

    std::this_thread::sleep_for(5ms);
    const auto before_set = clock::now();
    c.set_param(std::string{"ab"});
    const auto t1 = c.get_last_queried_at();

    EXPECT_GE(t1, before_set);
    EXPECT_GT(t1, t0);
}

TEST(ThreadCache, SetParamExceptionKeepsValue) {
    // set_param 에서 fn 이 예외 -> 호출한 쪽으로 나가고 값은 이전 그대로
    ctls::thread_manager tm;
    int_cache c{tm,
                [](std::optional<int> p) -> std::optional<int> {
                    if (*p < 0) {
                        throw std::runtime_error{"negative"};
                    }
                    return *p;
                },
                1,
                no_update};

    EXPECT_THROW(c.set_param(-1), std::runtime_error);
    EXPECT_EQ(c.get(), 1);

    // 예외 뒤에도 계속 쓸 수 있음 (_fn_mutex 가 풀려 있어야 함)
    c.set_param(5);
    EXPECT_EQ(c.get(), 5);
}

// ==================== 갱신 스레드 ====================

TEST(ThreadCache, PeriodicUpdate) {
    ctls::thread_manager tm;
    std::atomic<int> calls{0};
    int_cache c{tm,
                [&calls](std::optional<int>) -> std::optional<int> { return ++calls; },
                0,
                5ms};
    ASSERT_EQ(c.get(), 1);

    // 갱신 스레드가 주기마다 다시 계산
    EXPECT_TRUE(eventually([&] { return c.get().value_or(0) >= 3; }));
}

TEST(ThreadCache, PeriodicUsesLatestParam) {
    ctls::thread_manager tm;
    std::atomic<int> seen{0};
    int_cache c{tm,
                [&seen](std::optional<int> p) -> std::optional<int> {
                    seen = *p;
                    return *p;
                },
                1,
                5ms};

    c.set_param(9);
    seen = 0;
    // set_param 뒤의 갱신도 새 param 으로 실행
    EXPECT_TRUE(eventually([&] { return seen.load() == 9; }));
    EXPECT_EQ(c.get(), 9);
}

TEST(ThreadCache, PeriodicUpdatesLastQueriedAt) {
    ctls::thread_manager tm;
    int_cache c{tm, [](std::optional<int> p) -> std::optional<int> { return p; }, 1, 5ms};
    const auto t0 = c.get_last_queried_at();
    EXPECT_TRUE(eventually([&] { return c.get_last_queried_at() > t0; }));
}

TEST(ThreadCache, DestructorStopsWithoutExtraCall) {
    // 소멸할 때 fn 을 한 번 더 부르지 않고, 그 뒤로도 불리지 않음
    ctls::thread_manager tm;
    std::atomic<int> calls{0};
    {
        int_cache c{tm,
                    [&calls](std::optional<int> p) -> std::optional<int> {
                        ++calls;
                        return p;
                    },
                    1,
                    no_update};
    }
    EXPECT_EQ(calls.load(), 1);

    std::atomic<int> fast_calls{0};
    {
        int_cache c{tm,
                    [&fast_calls](std::optional<int> p) -> std::optional<int> {
                        ++fast_calls;
                        return p;
                    },
                    1,
                    1ms};
        ASSERT_TRUE(eventually([&] { return fast_calls.load() >= 3; }));
    }
    const int after = fast_calls.load();
    std::this_thread::sleep_for(30ms);
    EXPECT_EQ(fast_calls.load(), after);
}

TEST(ThreadCache, StoppedManagerKeepsFirstValue) {
    // thread_manager 가 이미 멈췄으면 run() 이 0 -> 갱신 스레드 없이 첫 값만 가짐
    ctls::thread_manager tm;
    tm.stop_all();

    std::atomic<int> calls{0};
    {
        int_cache c{tm,
                    [&calls](std::optional<int> p) -> std::optional<int> {
                        ++calls;
                        return p;
                    },
                    4,
                    1ms};
        EXPECT_EQ(c.get(), 4);
        std::this_thread::sleep_for(30ms);
        EXPECT_EQ(calls.load(), 1);

        // set_param 은 갱신 스레드 없이도 동작
        c.set_param(8);
        EXPECT_EQ(c.get(), 8);
    }
    EXPECT_EQ(calls.load(), 2);
}

TEST(ThreadCache, ManagerStopAllBeforeCacheDestroyed) {
    // stop_all 로 갱신 스레드가 먼저 끝나도 캐시 소멸은 문제없음
    ctls::thread_manager tm;
    std::atomic<int> calls{0};
    int_cache c{tm,
                [&calls](std::optional<int> p) -> std::optional<int> {
                    ++calls;
                    return p;
                },
                1,
                1ms};
    ASSERT_TRUE(eventually([&] { return calls.load() >= 2; }));

    tm.stop_all();
    const int after = calls.load();
    std::this_thread::sleep_for(30ms);
    EXPECT_EQ(calls.load(), after);
    EXPECT_EQ(c.get(), 1);
}

TEST(ThreadCache, PeriodicExceptionStopsUpdating) {
    // 갱신 스레드에서 fn 이 예외 -> 그 스레드는 끝나고 값은 마지막 것으로 남음
    ctls::thread_manager tm;
    std::atomic<int> calls{0};
    int_cache c{tm,
                [&calls](std::optional<int>) -> std::optional<int> {
                    const int n = ++calls;
                    if (n == 3) {
                        throw std::runtime_error{"boom"};
                    }
                    return n;
                },
                0,
                1ms};

    ASSERT_TRUE(eventually([&] { return calls.load() >= 3; }));
    std::this_thread::sleep_for(30ms);
    EXPECT_EQ(calls.load(), 3); // 더는 불리지 않음
    EXPECT_EQ(c.get(), 2);      // 예외 직전 값

    // set_param 은 여전히 동작
    c.set_param(0);
    EXPECT_EQ(c.get(), 4);
}

// ==================== fn 과 락 ====================

TEST(ThreadCache, GetDoesNotWaitForRunningFn) {
    // fn 이 오래 걸려도 get() 은 이전 값을 바로 돌려줌
    ctls::thread_manager tm;
    std::atomic<bool> slow{false};
    std::atomic<bool> in_fn{false};
    int_cache c{tm,
                [&](std::optional<int> p) -> std::optional<int> {
                    if (slow.load()) {
                        in_fn = true;
                        std::this_thread::sleep_for(300ms);
                        in_fn = false;
                    }
                    return p;
                },
                1,
                no_update};

    slow = true;
    std::jthread setter{[&c] { c.set_param(2); }};
    ASSERT_TRUE(eventually([&] { return in_fn.load(); }));

    const auto start = clock::now();
    const auto v = c.get();
    const auto waited = clock::now() - start;

    EXPECT_EQ(v, 1); // 아직 이전 값
    EXPECT_LT(waited, 100ms);

    setter.join();
    EXPECT_EQ(c.get(), 2);
}

TEST(ThreadCache, GetInsideFnNoDeadlock) {
    // fn 안에서 get() 을 불러도 데드락이 나지 않음 (데이터 락은 fn 밖에서만 잡음)
    ctls::thread_manager tm;
    std::atomic<int_cache*> self{nullptr};
    std::atomic<int> inner_gets{0};
    int_cache c{tm,
                [&](std::optional<int> p) -> std::optional<int> {
                    if (auto* s = self.load()) {
                        (void)s->get();
                        ++inner_gets;
                    }
                    return p;
                },
                1,
                1ms};
    self = &c;

    EXPECT_TRUE(eventually([&] { return inner_gets.load() >= 3; }));
    c.set_param(2); // set_param 쪽 fn 에서도 get()
    EXPECT_EQ(c.get(), 2);
    self = nullptr;
}

TEST(ThreadCache, OldResultDoesNotOverwriteNew) {
    // 갱신 스레드가 옛 param(1) 으로 느리게 도는 중에 set_param(5)
    // -> set_param 이 돌아온 뒤에는 옛 결과가 보이면 안 됨
    ctls::thread_manager tm;
    std::atomic<bool> in_slow{false};
    int_cache c{tm,
                [&in_slow](std::optional<int> p) -> std::optional<int> {
                    if (*p == 1) {
                        in_slow = true;
                        std::this_thread::sleep_for(100ms);
                        in_slow = false;
                    }
                    return p;
                },
                1,
                1ms};

    ASSERT_TRUE(eventually([&] { return in_slow.load(); })); // 갱신 스레드가 fn(1) 실행 중
    c.set_param(5);
    EXPECT_EQ(c.get(), 5);

    bool saw_old = false;
    const auto until = clock::now() + 300ms;
    while (clock::now() < until) {
        if (c.get() != 5) {
            saw_old = true;
        }
        std::this_thread::sleep_for(1ms);
    }
    EXPECT_FALSE(saw_old);
}

// ==================== 동시성 ====================
// ThreadSanitizer 없이 돌리면 데이터 경합을 증명하진 못함. 결과 불일치만 확인

TEST(ThreadCache, FnNeverRunsConcurrently) {
    constexpr int threads = 4;
    constexpr int per_thread = 50;

    ctls::thread_manager tm;
    std::atomic<int> in_flight{0};
    std::atomic<int> max_in_flight{0};
    std::atomic<int> calls{0};
    int_cache c{tm,
                [&](std::optional<int> p) -> std::optional<int> {
                    const int now = ++in_flight;
                    int prev = max_in_flight.load();
                    while (now > prev && !max_in_flight.compare_exchange_weak(prev, now)) {
                    }
                    ++calls;
                    std::this_thread::sleep_for(200us);
                    --in_flight;
                    return p;
                },
                0,
                1ms};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&c, t] {
                for (int i = 0; i < per_thread; ++i) {
                    c.set_param(t * per_thread + i);
                }
            });
        }
    }

    EXPECT_EQ(max_in_flight.load(), 1);
    EXPECT_GE(calls.load(), 1 + threads * per_thread);
}

TEST(ThreadCache, ConcurrentSetParamThenFinal) {
    // 여러 스레드가 set_param 한 뒤 마지막 set_param 결과가 남고, 갱신 뒤에도 유지
    constexpr int threads = 4;
    constexpr int per_thread = 100;

    ctls::thread_manager tm;
    str_cache c{tm, len, std::string{}, 1ms};
    std::atomic<bool> bad_read{false};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&c, t] {
                for (int i = 0; i < per_thread; ++i) {
                    c.set_param(std::string(static_cast<std::size_t>(t * 10 + i % 10), 'a'));
                }
            });
        }
        workers.emplace_back([&c, &bad_read] {
            for (int i = 0; i < 2000; ++i) {
                const auto v = c.get();
                if (!v || *v >= 40) {
                    bad_read = true; // 넣은 적 없는 값
                }
            }
        });
    }
    EXPECT_FALSE(bad_read.load());

    c.set_param(std::string(77, 'z'));
    EXPECT_EQ(c.get(), 77U);
    std::this_thread::sleep_for(20ms); // 갱신이 여러 번 돌아도 같은 param
    EXPECT_EQ(c.get(), 77U);
}

TEST(ThreadCache, RapidCreateDestroy) {
    // wait 0 으로 만들고 바로 소멸 반복 (스레드 시작 시점 / 소멸 순서 확인)
    ctls::thread_manager tm;
    for (int i = 0; i < 50; ++i) {
        int_cache c{tm, [](std::optional<int> p) -> std::optional<int> { return p; }, i, 0ms};
        EXPECT_EQ(c.get(), i);
    }
}