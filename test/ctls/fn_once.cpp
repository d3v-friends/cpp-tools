// [2026-12-10] ctls::fn_once 테스트
// - call(void fn)            : 한 번만 실행
// - call(result<> fn)        : ctls::call_once 와 같음. 실행한 호출만 fn 의 결과, 이미 실행됐으면 ok
// - call_with_result(fn)     : ctls::call_once_with_result 와 같음
//                              실행한 호출만 fn 의 result<T>, 이미 실행됐으면 failed("call_once_with_result: already called")
// - is_run()                 : fn 이 끝까지 실행됐으면 true (failed 를 돌려줘도 true, 예외면 false)
// - 세 함수는 같은 once_flag 를 씀 -> 어느 쪽이든 한 번 실행되면 나머지는 실행 안 함
#include <gtest/gtest.h>

#include <ctls/concurrency/fn_once.hpp>

#include <atomic>      // std::atomic
#include <chrono>      // std::chrono::milliseconds
#include <memory>      // std::unique_ptr, std::make_unique
#include <stdexcept>   // std::runtime_error
#include <string>      // std::string
#include <string_view> // std::string_view
#include <thread>      // std::jthread, std::this_thread::sleep_for
#include <type_traits> // std::is_*_v, std::is_same_v
#include <utility>     // std::move, std::declval, std::forward
#include <vector>      // std::vector

namespace {
    template <class F>
    concept can_call = requires(ctls::fn_once& o, F&& fn) { o.call(std::forward<F>(fn)); };

    template <class F>
    concept can_call_with_result =
        requires(ctls::fn_once& o, F&& fn) { o.call_with_result(std::forward<F>(fn)); };

    // call 의 반환 타입 (오버로드가 어느 쪽으로 갔는지)
    template <class F>
    using call_t = decltype(std::declval<ctls::fn_once&>().call(std::declval<F>()));

    constexpr std::string_view already_called = "call_once_with_result: already called";

    void void_fn() {}

    ctls::result<> ok_fn() {
        return ctls::ok;
    }

    ctls::result<int> int_fn() {
        return 42;
    }
} // namespace

// ==================== 컴파일 단계 확인 ====================

// 복사/이동 금지 (once_flag 를 가지고 있음)
static_assert(std::is_default_constructible_v<ctls::fn_once>);
static_assert(!std::is_copy_constructible_v<ctls::fn_once>);
static_assert(!std::is_copy_assignable_v<ctls::fn_once>);
static_assert(!std::is_move_constructible_v<ctls::fn_once>);
static_assert(!std::is_move_assignable_v<ctls::fn_once>);

// is_run 은 const 에서 호출 가능
static_assert(std::is_same_v<decltype(std::declval<const ctls::fn_once&>().is_run()), bool>);

// call : 반환 타입으로 오버로드가 갈림
static_assert(std::is_same_v<call_t<decltype(void_fn)&>, void>);
static_assert(std::is_same_v<call_t<decltype([] {})>, void>);
static_assert(std::is_same_v<call_t<decltype(ok_fn)&>, ctls::result<>>);
static_assert(std::is_same_v<call_t<decltype([] { return ctls::ok; })>, ctls::result<>>);
static_assert(std::is_same_v<
              call_t<decltype([] { return ctls::failed(std::string{"x"}); })>, ctls::result<>>);

// call 에서 막히는 것
static_assert(!can_call<decltype([] { return 1; })>);                              // int
static_assert(!can_call<decltype([]() -> ctls::result<int> { return 1; })>);       // result<T> 는 call_with_result
static_assert(!can_call<decltype([](int) {})>);                                    // 인자 필요

// call_with_result : result<T> 를 돌려주는 함수만
static_assert(can_call_with_result<decltype(int_fn)&>);
static_assert(std::is_same_v<
              decltype(std::declval<ctls::fn_once&>().call_with_result(int_fn)),
              ctls::result<int>>);
static_assert(!can_call_with_result<decltype([] {})>);                             // void
static_assert(!can_call_with_result<decltype([] { return ctls::ok; })>);           // result<> 는 call
static_assert(!can_call_with_result<decltype([] { return ctls::failed(std::string{"x"}); })>); // T 모름
static_assert(!can_call_with_result<decltype([] { return 1; })>);                  // result 아님

// ==================== 초기 상태 ====================

TEST(FnOnce, InitiallyNotRun) {
    const ctls::fn_once once;
    EXPECT_FALSE(once.is_run());
}

// ==================== call (void) ====================

TEST(FnOnce, VoidRunsOnce) {
    ctls::fn_once once;
    int count = 0;
    const auto fn = [&count] { ++count; };

    once.call(fn);
    once.call(fn);
    once.call(fn);

    EXPECT_EQ(count, 1);
    EXPECT_TRUE(once.is_run());
}

TEST(FnOnce, VoidFreeFunction) {
    ctls::fn_once once;
    once.call(void_fn);
    EXPECT_TRUE(once.is_run());
}

TEST(FnOnce, VoidExceptionAllowsRetry) {
    // 예외로 끝나면 실행 안 한 것으로 남음 -> is_run false, 다음 호출이 다시 실행
    ctls::fn_once once;
    int count = 0;

    EXPECT_THROW(once.call([&count] {
        ++count;
        throw std::runtime_error{"boom"};
    }),
                 std::runtime_error);
    EXPECT_FALSE(once.is_run());

    once.call([&count] { ++count; });
    EXPECT_TRUE(once.is_run());
    EXPECT_EQ(count, 2);
}

// ==================== call (result<>) ====================

TEST(FnOnce, ResultRunsOnceAndReturnsOk) {
    ctls::fn_once once;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<> {
        ++count;
        return ctls::ok;
    };

    EXPECT_TRUE(once.call(fn));
    EXPECT_TRUE(once.call(fn));
    EXPECT_EQ(count, 1);
    EXPECT_TRUE(once.is_run());
}

TEST(FnOnce, ResultReturnsFailedFromFirstCall) {
    ctls::fn_once once;
    auto r = once.call([] { return ctls::failed(std::string{"init failed"}); });
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, "init failed");
}

TEST(FnOnce, ResultFailedIsNotRetried) {
    // failed 여도 실행 완료 -> is_run true, 두 번째는 실행 안 하고 ok
    ctls::fn_once once;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<> {
        ++count;
        return ctls::failed(std::string{"init failed"});
    };

    EXPECT_FALSE(once.call(fn));
    EXPECT_TRUE(once.is_run());
    EXPECT_TRUE(once.call(fn));
    EXPECT_EQ(count, 1);
}

TEST(FnOnce, ResultExceptionAllowsRetry) {
    ctls::fn_once once;
    int count = 0;

    EXPECT_THROW((void)once.call([&count]() -> ctls::result<> {
        ++count;
        throw std::runtime_error{"boom"};
    }),
                 std::runtime_error);
    EXPECT_FALSE(once.is_run());

    EXPECT_TRUE(once.call(ok_fn));
    EXPECT_TRUE(once.is_run());
    EXPECT_EQ(count, 1);
}

TEST(FnOnce, ResultMoveOnlyLambda) {
    ctls::fn_once once;
    auto p = std::make_unique<int>(7);
    int seen = 0;
    auto r = once.call([p = std::move(p), &seen]() -> ctls::result<> {
        seen = *p;
        return ctls::ok;
    });
    EXPECT_TRUE(r);
    EXPECT_EQ(seen, 7);
}

// ==================== call_with_result ====================

TEST(FnOnce, WithResultFirstCallGetsValue) {
    ctls::fn_once once;
    auto r = once.call_with_result(int_fn);
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, 42);
    EXPECT_TRUE(once.is_run());
}

TEST(FnOnce, WithResultSecondCallIsAlreadyCalled) {
    ctls::fn_once once;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<int> { return ++count; };

    auto first = once.call_with_result(fn);
    ASSERT_TRUE(first);
    EXPECT_EQ(*first, 1);

    auto second = once.call_with_result(fn);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.extract_failed().message, already_called);
    EXPECT_EQ(count, 1);
}

TEST(FnOnce, WithResultFailedIsNotRetried) {
    ctls::fn_once once;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<int> {
        ++count;
        return ctls::failed(std::string{"init failed"});
    };

    auto first = once.call_with_result(fn);
    ASSERT_FALSE(first);
    EXPECT_EQ(first.extract_failed().message, "init failed");
    EXPECT_TRUE(once.is_run());

    auto second = once.call_with_result(fn);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.extract_failed().message, already_called);
    EXPECT_EQ(count, 1);
}

TEST(FnOnce, WithResultExceptionAllowsRetry) {
    ctls::fn_once once;
    int count = 0;

    EXPECT_THROW((void)once.call_with_result([&count]() -> ctls::result<int> {
        ++count;
        throw std::runtime_error{"boom"};
    }),
                 std::runtime_error);
    EXPECT_FALSE(once.is_run());

    auto r = once.call_with_result([&count]() -> ctls::result<int> { return ++count; });
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, 2);
    EXPECT_TRUE(once.is_run());
}

TEST(FnOnce, WithResultMoveOnlyValueAndLambda) {
    ctls::fn_once once;
    auto p = std::make_unique<int>(7);
    auto r = once.call_with_result(
        [p = std::move(p)]() mutable -> ctls::result<std::unique_ptr<int>> { return std::move(p); });
    ASSERT_TRUE(r);
    ASSERT_NE(*r, nullptr);
    EXPECT_EQ(**r, 7);
}

// ==================== 함수끼리 flag 공유 ====================

TEST(FnOnce, VoidThenResultSkipped) {
    ctls::fn_once once;
    bool second_ran = false;
    once.call(void_fn);
    EXPECT_TRUE(once.call([&second_ran] {
        second_ran = true;
        return ctls::failed(std::string{"should not run"});
    }));
    EXPECT_FALSE(second_ran);
}

TEST(FnOnce, ResultThenWithResultIsAlreadyCalled) {
    ctls::fn_once once;
    EXPECT_TRUE(once.call(ok_fn));
    auto r = once.call_with_result(int_fn);
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, already_called);
}

TEST(FnOnce, WithResultThenVoidSkipped) {
    ctls::fn_once once;
    bool second_ran = false;
    ASSERT_TRUE(once.call_with_result(int_fn));
    once.call([&second_ran] { second_ran = true; });
    EXPECT_FALSE(second_ran);
}

TEST(FnOnce, SeparateInstancesRunSeparately) {
    ctls::fn_once a;
    ctls::fn_once b;
    int count = 0;
    const auto fn = [&count] { ++count; };
    a.call(fn);
    b.call(fn);
    EXPECT_EQ(count, 2);
    EXPECT_TRUE(a.is_run());
    EXPECT_TRUE(b.is_run());
}

// ==================== 동시성 ====================

TEST(FnOnce, ConcurrentVoidRunsOnce) {
    constexpr int threads = 8;

    ctls::fn_once once;
    std::atomic<int> count{0};
    std::atomic<int> run_seen{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                once.call([&count] {
                    std::this_thread::sleep_for(std::chrono::milliseconds{20});
                    ++count;
                });
                // call 이 돌아오면 누가 실행했든 is_run 은 true
                if (once.is_run()) {
                    ++run_seen;
                }
            });
        }
    }
    EXPECT_EQ(count.load(), 1);
    EXPECT_EQ(run_seen.load(), threads);
}

TEST(FnOnce, ConcurrentResultFailedOnlyRunnerGetsIt) {
    constexpr int threads = 8;

    ctls::fn_once once;
    std::atomic<int> count{0};
    std::atomic<int> fails{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                auto r = once.call([&count]() -> ctls::result<> {
                    std::this_thread::sleep_for(std::chrono::milliseconds{20});
                    ++count;
                    return ctls::failed(std::string{"init failed"});
                });
                if (!r) {
                    ++fails;
                }
            });
        }
    }
    EXPECT_EQ(count.load(), 1);
    EXPECT_EQ(fails.load(), 1);
}

TEST(FnOnce, ConcurrentWithResultOnlyRunnerGetsValue) {
    constexpr int threads = 8;

    ctls::fn_once once;
    std::atomic<int> count{0};
    std::atomic<int> values{0};
    std::atomic<int> already{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                auto r = once.call_with_result([&count]() -> ctls::result<int> {
                    std::this_thread::sleep_for(std::chrono::milliseconds{20});
                    ++count;
                    return 42;
                });
                if (r) {
                    if (*r == 42) {
                        ++values;
                    }
                } else if (r.extract_failed().message == already_called) {
                    ++already;
                }
            });
        }
    }
    EXPECT_EQ(count.load(), 1);
    EXPECT_EQ(values.load(), 1);
    EXPECT_EQ(already.load(), threads - 1);
}

TEST(FnOnce, ConcurrentWaitersSeeSideEffect) {
    // call 이 끝나고 돌아온 스레드는 모두 fn 의 쓰기를 볼 수 있어야 함
    constexpr int threads = 8;

    ctls::fn_once once;
    int value = 0; // atomic 아님: call_once 의 동기화로 보호
    std::atomic<int> seen{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                once.call([&value] {
                    std::this_thread::sleep_for(std::chrono::milliseconds{20});
                    value = 42;
                });
                if (value == 42) {
                    ++seen;
                }
            });
        }
    }
    EXPECT_EQ(seen.load(), threads);
}