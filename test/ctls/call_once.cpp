// [2026-12-09] ctls::call_once(flag, fn) 테스트
// - fn 은 한 번만 실행되고, 실행한 호출만 fn 의 결과(result<>)를 받음. 이미 실행됐으면 ok
// - fn 이 failed 를 돌려줘도 실행 완료로 보고 다시 실행하지 않음
// - fn 이 예외를 던지면 실행 안 한 것으로 남아서 다음 호출이 다시 실행함
// - move-only 람다도 받음, using namespace 에서 std::call_once 보다 먼저 골라짐
// - [2026-12-09] call_once_with_result(flag, fn) : fn 이 result<T> 를 돌려줌
//   실행한 호출만 fn 의 결과, 이미 실행됐으면 failed("call_once_with_result: already called")
#include <gtest/gtest.h>

#include <ctls/concurrency/call_once.hpp>

#include <atomic>      // std::atomic
#include <chrono>      // std::chrono::milliseconds
#include <memory>      // std::unique_ptr, std::make_unique
#include <mutex>       // std::once_flag
#include <stdexcept>   // std::runtime_error
#include <string>      // std::string
#include <string_view> // std::string_view
#include <thread>      // std::jthread, std::this_thread::sleep_for
#include <type_traits> // std::is_same_v
#include <utility>     // std::move, std::declval
#include <vector>      // std::vector

namespace {
    template <class F>
    concept can_call_once = requires(std::once_flag& f, F&& fn) {
        ctls::call_once(f, std::forward<F>(fn));
    };

    template <class F>
    concept can_call_once_with_result = requires(std::once_flag& f, F&& fn) {
        ctls::call_once_with_result(f, std::forward<F>(fn));
    };

    constexpr std::string_view already_called = "call_once_with_result: already called";

    ctls::result<int> int_fn() {
        return 42;
    }

    ctls::result<> ok_fn() {
        return ctls::ok;
    }

    // using namespace 인 상태에서 이름만으로 불렀을 때 반환 타입
    // (std::call_once 가 골라지면 void)
    namespace adl_check {
        using namespace ctls;
        using picked = decltype(call_once(std::declval<std::once_flag&>(), [] { return ok; }));
    } // namespace adl_check
} // namespace

// ==================== 컴파일 단계 확인 ====================

static_assert(std::is_same_v<adl_check::picked, ctls::result<>>);

// fn 이 돌려줄 수 있는 타입
static_assert(can_call_once<decltype(ok_fn)&>);
static_assert(can_call_once<decltype([] { return ctls::ok; })>);
static_assert(can_call_once<decltype([] { return ctls::failed(std::string{"x"}); })>);
static_assert(can_call_once<decltype([]() -> ctls::result<> { return ctls::ok; })>);

// 막히는 것
static_assert(!can_call_once<decltype([] {})>);                             // void
static_assert(!can_call_once<decltype([] { return 1; })>);                  // int
static_assert(!can_call_once<decltype([]() -> ctls::result<int> { return 1; })>); // 다른 result
static_assert(!can_call_once<decltype([](int) { return ctls::ok; })>);      // 인자 필요

// call_once_with_result : result<T> 를 돌려주는 함수만
static_assert(can_call_once_with_result<decltype(int_fn)&>);
static_assert(can_call_once_with_result<decltype([]() -> ctls::result<int> { return 1; })>);
static_assert(can_call_once_with_result<decltype([]() -> ctls::result<std::string> {
    return std::string{"s"};
})>);
static_assert(std::is_same_v<
              decltype(ctls::call_once_with_result(std::declval<std::once_flag&>(), int_fn)),
              ctls::result<int>>);
static_assert(!can_call_once_with_result<decltype([] { return ctls::ok; })>);       // result<> 는 call_once
static_assert(!can_call_once_with_result<decltype([]() -> ctls::result<> { return ctls::ok; })>);
static_assert(!can_call_once_with_result<decltype([] { return ctls::failed(std::string{"x"}); })>); // T 모름
static_assert(!can_call_once_with_result<decltype([] { return 1; })>);              // result 아님
static_assert(!can_call_once_with_result<decltype([] {})>);                         // void
static_assert(!can_call_once_with_result<decltype([](int) -> ctls::result<int> { return 1; })>); // 인자 필요

// ==================== 기본 동작 ====================

TEST(CallOnce, RunsOnceAndReturnsOk) {
    std::once_flag flag;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<> {
        ++count;
        return ctls::ok;
    };

    EXPECT_TRUE(ctls::call_once(flag, fn));
    EXPECT_TRUE(ctls::call_once(flag, fn));
    EXPECT_TRUE(ctls::call_once(flag, fn));
    EXPECT_EQ(count, 1);
}

TEST(CallOnce, FreeFunction) {
    std::once_flag flag;
    EXPECT_TRUE(ctls::call_once(flag, ok_fn));
}

TEST(CallOnce, ReturnsFailedFromFirstCall) {
    std::once_flag flag;
    auto r = ctls::call_once(flag, [] { return ctls::failed(std::string{"init failed"}); });
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, "init failed");
}

TEST(CallOnce, FailedIsNotRetried) {
    // failed 를 돌려줘도 실행 완료 -> 두 번째 호출은 fn 을 실행하지 않고 ok
    std::once_flag flag;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<> {
        ++count;
        return ctls::failed(std::string{"init failed"});
    };

    EXPECT_FALSE(ctls::call_once(flag, fn));
    EXPECT_TRUE(ctls::call_once(flag, fn));
    EXPECT_EQ(count, 1);
}

TEST(CallOnce, OtherFunctionSkippedAfterRun) {
    // 같은 flag 면 다른 함수를 넘겨도 실행 안 함
    std::once_flag flag;
    bool second_ran = false;
    EXPECT_TRUE(ctls::call_once(flag, ok_fn));
    EXPECT_TRUE(ctls::call_once(flag, [&second_ran] {
        second_ran = true;
        return ctls::failed(std::string{"should not run"});
    }));
    EXPECT_FALSE(second_ran);
}

TEST(CallOnce, DifferentFlagsRunSeparately) {
    std::once_flag a;
    std::once_flag b;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<> {
        ++count;
        return ctls::ok;
    };
    EXPECT_TRUE(ctls::call_once(a, fn));
    EXPECT_TRUE(ctls::call_once(b, fn));
    EXPECT_EQ(count, 2);
}

TEST(CallOnce, ExceptionAllowsRetry) {
    // 예외로 끝나면 flag 가 설정되지 않음 -> 다음 호출이 다시 실행
    std::once_flag flag;
    int count = 0;
    const auto throwing = [&count]() -> ctls::result<> {
        ++count;
        throw std::runtime_error{"boom"};
    };
    const auto ok_once = [&count]() -> ctls::result<> {
        ++count;
        return ctls::ok;
    };

    EXPECT_THROW((void)ctls::call_once(flag, throwing), std::runtime_error);
    EXPECT_TRUE(ctls::call_once(flag, ok_once));
    EXPECT_TRUE(ctls::call_once(flag, ok_once)); // 이제 실행 완료
    EXPECT_EQ(count, 2);
}

// ==================== 함수 객체 ====================

TEST(CallOnce, MoveOnlyLambda) {
    std::once_flag flag;
    auto p = std::make_unique<int>(7);
    int seen = 0;
    auto r = ctls::call_once(flag, [p = std::move(p), &seen]() -> ctls::result<> {
        seen = *p;
        return ctls::ok;
    });
    EXPECT_TRUE(r);
    EXPECT_EQ(seen, 7);
}

TEST(CallOnce, MutableLambdaState) {
    // mutable 람다도 받음 (lvalue 로 넘기면 원본 상태가 바뀜)
    std::once_flag flag;
    auto fn = [n = 0]() mutable -> ctls::result<> {
        ++n;
        return n == 1 ? ctls::result<>{ctls::ok} : ctls::failed(std::string{"twice"});
    };
    EXPECT_TRUE(ctls::call_once(flag, fn));
}

TEST(CallOnce, UnqualifiedCallPicksCtls) {
    // using namespace ctls 에서 이름만 써도 std::call_once 가 아니라 ctls 쪽
    using namespace ctls;
    std::once_flag flag;
    auto r = call_once(flag, [] { return failed(std::string{"x"}); });
    EXPECT_FALSE(r);
}

// ==================== 동시성 ====================

TEST(CallOnce, ConcurrentRunsOnce) {
    constexpr int threads = 8;

    std::once_flag flag;
    std::atomic<int> count{0};
    std::atomic<int> oks{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                auto r = ctls::call_once(flag, [&count]() -> ctls::result<> {
                    std::this_thread::sleep_for(std::chrono::milliseconds{20});
                    ++count;
                    return ctls::ok;
                });
                if (r) {
                    ++oks;
                }
            });
        }
    }
    EXPECT_EQ(count.load(), 1);
    EXPECT_EQ(oks.load(), threads);
}

TEST(CallOnce, ConcurrentFailedOnlyRunnerGetsIt) {
    // fn 을 실행한 스레드 하나만 failed, 나머지는 ok
    constexpr int threads = 8;

    std::once_flag flag;
    std::atomic<int> count{0};
    std::atomic<int> fails{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                auto r = ctls::call_once(flag, [&count]() -> ctls::result<> {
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

TEST(CallOnce, ConcurrentWaitersSeeSideEffect) {
    // call_once 가 끝나고 돌아온 스레드는 모두 fn 의 결과(쓰기)를 볼 수 있어야 함
    constexpr int threads = 8;

    std::once_flag flag;
    int value = 0; // atomic 아님: call_once 의 동기화로 보호
    std::atomic<int> seen{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                (void)ctls::call_once(flag, [&value]() -> ctls::result<> {
                    std::this_thread::sleep_for(std::chrono::milliseconds{20});
                    value = 42;
                    return ctls::ok;
                });
                if (value == 42) {
                    ++seen;
                }
            });
        }
    }
    EXPECT_EQ(seen.load(), threads);
}

// ==================== call_once_with_result ====================

TEST(CallOnceWithResult, FirstCallGetsValue) {
    std::once_flag flag;
    auto r = ctls::call_once_with_result(flag, int_fn);
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, 42);
}

TEST(CallOnceWithResult, SecondCallIsAlreadyCalled) {
    std::once_flag flag;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<int> { return ++count; };

    auto first = ctls::call_once_with_result(flag, fn);
    ASSERT_TRUE(first);
    EXPECT_EQ(*first, 1);

    auto second = ctls::call_once_with_result(flag, fn);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.extract_failed().message, already_called);
    EXPECT_EQ(count, 1);
}

TEST(CallOnceWithResult, ReturnsFailedFromFirstCall) {
    std::once_flag flag;
    auto r = ctls::call_once_with_result(
        flag, []() -> ctls::result<int> { return ctls::failed(std::string{"init failed"}); });
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, "init failed");
}

TEST(CallOnceWithResult, FailedIsNotRetried) {
    // fn 이 failed 여도 실행 완료 -> 두 번째는 already called
    std::once_flag flag;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<int> {
        ++count;
        return ctls::failed(std::string{"init failed"});
    };

    auto first = ctls::call_once_with_result(flag, fn);
    ASSERT_FALSE(first);
    EXPECT_EQ(first.extract_failed().message, "init failed");

    auto second = ctls::call_once_with_result(flag, fn);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.extract_failed().message, already_called);
    EXPECT_EQ(count, 1);
}

TEST(CallOnceWithResult, SharesFlagWithCallOnce) {
    // 같은 once_flag 면 call_once 로 이미 실행한 뒤에는 실행 안 함
    std::once_flag flag;
    EXPECT_TRUE(ctls::call_once(flag, ok_fn));
    auto r = ctls::call_once_with_result(flag, int_fn);
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, already_called);
}

TEST(CallOnceWithResult, ExceptionAllowsRetry) {
    // 예외로 끝나면 flag 가 설정되지 않음 -> 다음 호출이 다시 실행
    std::once_flag flag;
    int count = 0;
    const auto throwing = [&count]() -> ctls::result<int> {
        ++count;
        throw std::runtime_error{"boom"};
    };

    EXPECT_THROW((void)ctls::call_once_with_result(flag, throwing), std::runtime_error);
    auto r = ctls::call_once_with_result(flag, [&count]() -> ctls::result<int> { return ++count; });
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, 2);
}

TEST(CallOnceWithResult, MoveOnlyValue) {
    // T 가 move-only 여도 됨
    std::once_flag flag;
    auto r = ctls::call_once_with_result(
        flag, []() -> ctls::result<std::unique_ptr<int>> { return std::make_unique<int>(7); });
    ASSERT_TRUE(r);
    ASSERT_NE(*r, nullptr);
    EXPECT_EQ(**r, 7);
}

TEST(CallOnceWithResult, MoveOnlyLambda) {
    std::once_flag flag;
    auto p = std::make_unique<std::string>("captured");
    auto r = ctls::call_once_with_result(
        flag, [p = std::move(p)]() -> ctls::result<std::string> { return *p; });
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, "captured");
}

TEST(CallOnceWithResult, ConcurrentOnlyRunnerGetsValue) {
    // 실행한 스레드 하나만 값, 나머지는 already called
    constexpr int threads = 8;

    std::once_flag flag;
    std::atomic<int> count{0};
    std::atomic<int> values{0};
    std::atomic<int> already{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                auto r = ctls::call_once_with_result(flag, [&count]() -> ctls::result<int> {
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