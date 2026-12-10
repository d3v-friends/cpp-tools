// [2026-12-10] ctls::fn_once 테스트
// - call_once(fn) : fn 이 result<> / ok / failed 를 돌려주면 result<>, result<T> 를 돌려주면 result<T>
//                   실행한 호출만 fn 의 결과, 이미 실행됐으면 failed("already called")
// - fn 이 failed 를 돌려줘도 실행 완료 -> 다시 실행하지 않음, is_called() 는 true
// - fn 이 예외를 던지면 실행 안 한 것으로 남음 -> is_called() 는 false, 다음 호출이 다시 실행
// - void / int / 인자가 필요한 함수는 컴파일 단계에서 막힘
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
    concept can_call_once =
        requires(ctls::fn_once& o, F&& fn) { o.call_once(std::forward<F>(fn)); };

    // call_once 의 반환 타입
    template <class F>
    using call_once_t = decltype(std::declval<ctls::fn_once&>().call_once(std::declval<F>()));

    constexpr std::string_view already_called = "already called";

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

// is_called 는 const 에서 호출 가능, noexcept
static_assert(std::is_same_v<decltype(std::declval<const ctls::fn_once&>().is_called()), bool>);
static_assert(noexcept(std::declval<const ctls::fn_once&>().is_called()));

// call_once 반환 타입 : result<> 계열은 result<>, result<T> 는 그대로
static_assert(std::is_same_v<call_once_t<decltype(ok_fn)&>, ctls::result<>>);
static_assert(std::is_same_v<call_once_t<decltype([] { return ctls::ok; })>, ctls::result<>>);
static_assert(std::is_same_v<
              call_once_t<decltype([] { return ctls::failed(std::string{"x"}); })>,
              ctls::result<>>);
static_assert(std::is_same_v<call_once_t<decltype(int_fn)&>, ctls::result<int>>);
static_assert(std::is_same_v<
              call_once_t<decltype([]() -> ctls::result<std::string> { return std::string{}; })>,
              ctls::result<std::string>>);
static_assert(std::is_same_v<
              call_once_t<decltype([]() -> ctls::result<std::unique_ptr<int>> {
                  return std::make_unique<int>(1);
              })>,
              ctls::result<std::unique_ptr<int>>>);

// 막히는 것
static_assert(!can_call_once<decltype([] {})>);                               // void
static_assert(!can_call_once<decltype([] { return 1; })>);                    // int
static_assert(!can_call_once<decltype([](int) { return ctls::ok; })>);        // 인자 필요
static_assert(!can_call_once<decltype([](int) -> ctls::result<int> { return 1; })>);

// ==================== 초기 상태 ====================

TEST(FnOnce, InitiallyNotCalled) {
    const ctls::fn_once once;
    EXPECT_FALSE(once.is_called());
}

// ==================== result<> ====================

TEST(FnOnce, ResultVoidRunsOnce) {
    ctls::fn_once once;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<> {
        ++count;
        return ctls::ok;
    };

    EXPECT_TRUE(once.call_once(fn));
    EXPECT_TRUE(once.is_called());

    auto second = once.call_once(fn);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.extract_failed().message, already_called);
    EXPECT_EQ(count, 1);
}

TEST(FnOnce, ResultVoidFreeFunction) {
    ctls::fn_once once;
    EXPECT_TRUE(once.call_once(ok_fn));
    EXPECT_TRUE(once.is_called());
}

TEST(FnOnce, OkOnlyLambda) {
    // ok 만 돌려주는 람다 -> result<>
    ctls::fn_once once;
    EXPECT_TRUE(once.call_once([] { return ctls::ok; }));
}

TEST(FnOnce, FailedOnlyLambda) {
    // failed 만 돌려주는 람다 -> result<>
    ctls::fn_once once;
    auto r = once.call_once([] { return ctls::failed(std::string{"init failed"}); });
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, "init failed");
    EXPECT_TRUE(once.is_called()); // 실패해도 실행 완료
}

TEST(FnOnce, ResultVoidFailedIsNotRetried) {
    ctls::fn_once once;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<> {
        ++count;
        return ctls::failed(std::string{"init failed"});
    };

    auto first = once.call_once(fn);
    ASSERT_FALSE(first);
    EXPECT_EQ(first.extract_failed().message, "init failed");

    auto second = once.call_once(fn);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.extract_failed().message, already_called); // fn 의 실패가 아니라 already called
    EXPECT_EQ(count, 1);
}

// ==================== result<T> ====================

TEST(FnOnce, ResultIntFirstCallGetsValue) {
    ctls::fn_once once;
    auto r = once.call_once(int_fn);
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, 42);
    EXPECT_TRUE(once.is_called());
}

TEST(FnOnce, ResultIntSecondCallIsAlreadyCalled) {
    ctls::fn_once once;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<int> { return ++count; };

    auto first = once.call_once(fn);
    ASSERT_TRUE(first);
    EXPECT_EQ(*first, 1);

    auto second = once.call_once([]() -> ctls::result<int> { return 7; }); // 실행 안 됨
    ASSERT_FALSE(second);
    EXPECT_EQ(second.extract_failed().message, already_called);
    EXPECT_EQ(count, 1);
}

TEST(FnOnce, ResultIntFailedIsNotRetried) {
    ctls::fn_once once;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<int> {
        ++count;
        return ctls::failed(std::string{"init failed"});
    };

    auto first = once.call_once(fn);
    ASSERT_FALSE(first);
    EXPECT_EQ(first.extract_failed().message, "init failed");
    EXPECT_TRUE(once.is_called());

    auto second = once.call_once(fn);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.extract_failed().message, already_called);
    EXPECT_EQ(count, 1);
}

TEST(FnOnce, ResultString) {
    ctls::fn_once once;
    auto r = once.call_once([]() -> ctls::result<std::string> { return std::string{"hello"}; });
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, "hello");
}

// ==================== 예외 ====================

TEST(FnOnce, ResultVoidExceptionAllowsRetry) {
    // 예외로 끝나면 flag 가 설정되지 않음 -> is_called false, 다음 호출이 다시 실행
    ctls::fn_once once;
    int count = 0;

    EXPECT_THROW((void)once.call_once([&count]() -> ctls::result<> {
        ++count;
        throw std::runtime_error{"boom"};
    }),
                 std::runtime_error);
    EXPECT_FALSE(once.is_called());

    EXPECT_TRUE(once.call_once([&count]() -> ctls::result<> {
        ++count;
        return ctls::ok;
    }));
    EXPECT_TRUE(once.is_called());
    EXPECT_EQ(count, 2);
}

TEST(FnOnce, ResultIntExceptionAllowsRetry) {
    ctls::fn_once once;
    int count = 0;

    EXPECT_THROW((void)once.call_once([&count]() -> ctls::result<int> {
        ++count;
        throw std::runtime_error{"boom"};
    }),
                 std::runtime_error);
    EXPECT_FALSE(once.is_called());

    auto r = once.call_once([&count]() -> ctls::result<int> { return ++count; });
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, 2);
    EXPECT_TRUE(once.is_called());
}

// ==================== 함수 객체 ====================

TEST(FnOnce, MoveOnlyLambda) {
    ctls::fn_once once;
    auto p = std::make_unique<int>(7);
    int seen = 0;
    auto r = once.call_once([p = std::move(p), &seen]() -> ctls::result<> {
        seen = *p;
        return ctls::ok;
    });
    EXPECT_TRUE(r);
    EXPECT_EQ(seen, 7);
}

TEST(FnOnce, MoveOnlyValueAndLambda) {
    ctls::fn_once once;
    auto p = std::make_unique<int>(9);
    auto r = once.call_once(
        [p = std::move(p)]() mutable -> ctls::result<std::unique_ptr<int>> { return std::move(p); });
    ASSERT_TRUE(r);
    ASSERT_NE(*r, nullptr);
    EXPECT_EQ(**r, 9);
}

TEST(FnOnce, MutableLvalueLambda) {
    // lvalue 로 넘기면 복사하지 않고 원본을 실행 -> 원본 상태가 바뀜
    ctls::fn_once once;
    auto fn = [n = 0]() mutable -> ctls::result<int> { return ++n; };
    auto r = once.call_once(fn);
    ASSERT_TRUE(r);
    EXPECT_EQ(*r, 1);
    EXPECT_EQ(*fn(), 2); // 원본의 n 이 1 이 되어 있음
}

// ==================== 타입이 달라도 flag 공유 ====================

TEST(FnOnce, ResultVoidThenResultInt) {
    ctls::fn_once once;
    EXPECT_TRUE(once.call_once(ok_fn));
    auto r = once.call_once(int_fn);
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, already_called);
}

TEST(FnOnce, ResultIntThenResultVoid) {
    ctls::fn_once once;
    bool second_ran = false;
    ASSERT_TRUE(once.call_once(int_fn));
    auto r = once.call_once([&second_ran]() -> ctls::result<> {
        second_ran = true;
        return ctls::ok;
    });
    ASSERT_FALSE(r);
    EXPECT_EQ(r.extract_failed().message, already_called);
    EXPECT_FALSE(second_ran);
}

TEST(FnOnce, SeparateInstancesRunSeparately) {
    ctls::fn_once a;
    ctls::fn_once b;
    int count = 0;
    const auto fn = [&count]() -> ctls::result<> {
        ++count;
        return ctls::ok;
    };
    EXPECT_TRUE(a.call_once(fn));
    EXPECT_TRUE(b.call_once(fn));
    EXPECT_EQ(count, 2);
    EXPECT_TRUE(a.is_called());
    EXPECT_TRUE(b.is_called());
}

// ==================== 동시성 ====================

TEST(FnOnce, ConcurrentResultVoidOnlyRunnerGetsOk) {
    // 실행한 스레드 하나만 ok, 나머지는 already called
    constexpr int threads = 8;

    ctls::fn_once once;
    std::atomic<int> count{0};
    std::atomic<int> oks{0};
    std::atomic<int> already{0};
    std::atomic<int> called_seen{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                auto r = once.call_once([&count]() -> ctls::result<> {
                    std::this_thread::sleep_for(std::chrono::milliseconds{20});
                    ++count;
                    return ctls::ok;
                });
                if (r) {
                    ++oks;
                } else if (r.extract_failed().message == already_called) {
                    ++already;
                }
                // call_once 가 돌아오면 누가 실행했든 is_called 는 true
                if (once.is_called()) {
                    ++called_seen;
                }
            });
        }
    }
    EXPECT_EQ(count.load(), 1);
    EXPECT_EQ(oks.load(), 1);
    EXPECT_EQ(already.load(), threads - 1);
    EXPECT_EQ(called_seen.load(), threads);
}

TEST(FnOnce, ConcurrentResultIntOnlyRunnerGetsValue) {
    constexpr int threads = 8;

    ctls::fn_once once;
    std::atomic<int> count{0};
    std::atomic<int> values{0};
    std::atomic<int> already{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                auto r = once.call_once([&count]() -> ctls::result<int> {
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

TEST(FnOnce, ConcurrentFailedOnlyRunnerGetsIt) {
    // fn 의 실패는 실행한 스레드 하나만, 나머지는 already called
    constexpr int threads = 8;

    ctls::fn_once once;
    std::atomic<int> count{0};
    std::atomic<int> init_failed{0};
    std::atomic<int> already{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                auto r = once.call_once([&count]() -> ctls::result<> {
                    std::this_thread::sleep_for(std::chrono::milliseconds{20});
                    ++count;
                    return ctls::failed(std::string{"init failed"});
                });
                if (!r) {
                    const auto msg = r.extract_failed().message;
                    if (msg == "init failed") {
                        ++init_failed;
                    } else if (msg == already_called) {
                        ++already;
                    }
                }
            });
        }
    }
    EXPECT_EQ(count.load(), 1);
    EXPECT_EQ(init_failed.load(), 1);
    EXPECT_EQ(already.load(), threads - 1);
}

TEST(FnOnce, ConcurrentWaitersSeeSideEffect) {
    // call_once 가 끝나고 돌아온 스레드는 모두 fn 의 쓰기를 볼 수 있어야 함
    constexpr int threads = 8;

    ctls::fn_once once;
    int value = 0; // atomic 아님: std::call_once 의 동기화로 보호
    std::atomic<int> seen{0};
    {
        std::vector<std::jthread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&] {
                (void)once.call_once([&value]() -> ctls::result<> {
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