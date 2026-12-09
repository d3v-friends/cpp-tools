#pragma once
#include <concepts>   // std::invocable, std::same_as
#include <functional> // std::invoke
#include <mutex>      // std::once_flag, std::call_once
#include <optional>   // std::optional
#include <string>     // std::string
#include <type_traits> // std::invoke_result_t, std::remove_cvref_t, std::false_type, std::true_type
#include <utility> // std::forward, std::move

#include "ctls/error/result.hpp"

namespace ctls {
    template <class F>
    concept once_fn =
        std::invocable<F> &&
        (std::same_as<std::remove_cvref_t<std::invoke_result_t<F>>, result<>> ||
         std::same_as<std::remove_cvref_t<std::invoke_result_t<F>>, ok_result> ||
         std::same_as<std::remove_cvref_t<std::invoke_result_t<F>>, failed_result>);

    // std::call_once 로 fn 을 한 번만 실행하고 그 결과를 돌려줌
    // - fn 을 실제로 실행한 호출만 fn 의 결과를 받음. 이미 실행됐으면 ok
    // - fn 이 failed 를 돌려줘도 "실행 완료"라서 다시 실행하지 않음
    // - fn 이 예외를 던지면 실행 안 한 것으로 남아서 다음 호출이 다시 실행함
    template <once_fn F> result<> call_once(std::once_flag& flag, F&& fn) {
        result<> res;
        std::call_once(flag, [&res, &fn] { res = std::invoke(std::forward<F>(fn)); });
        return res;
    }

    // result<T> 인지 (T 는 void 가 아님)
    template <class R> struct is_value_result : std::false_type {};
    template <class T> struct is_value_result<result<T>> : std::true_type {};
    template <> struct is_value_result<result<void>> : std::false_type {};

    // fn 이 result<T> 를 돌려줘야 함 (T != void)
    // - result<> 는 call_once 를 씀
    // - failed(...) 만 돌려주는 람다는 T 를 알 수 없으므로 -> result<T> 를 직접 적어야 함
    template <class F>
    concept once_result_fn =
        std::invocable<F> &&
        is_value_result<std::remove_cvref_t<std::invoke_result_t<F>>>::value;

    // std::call_once 로 fn 을 한 번만 실행하고, 실행한 호출만 fn 의 result<T> 를 받음
    // - 이미 실행됐으면 돌려줄 T 가 없으므로 failed("call_once_with_result: already
    // called")
    // - fn 이 failed 를 돌려줘도 "실행 완료"라서 다시 실행하지 않음
    // - fn 이 예외를 던지면 실행 안 한 것으로 남아서 다음 호출이 다시 실행함
    template <once_result_fn F>
    std::remove_cvref_t<std::invoke_result_t<F>>
    call_once_with_result(std::once_flag& flag, F&& fn) {
        // result<T> 는 기본 생성자가 없어서 optional 로 "아직 없음" 을 표현
        std::optional<std::remove_cvref_t<std::invoke_result_t<F>>> res;
        std::call_once(
            flag, [&res, &fn] { res.emplace(std::invoke(std::forward<F>(fn))); });
        if (!res) {
            return failed(std::string{"call_once_with_result: already called"});
        }
        return std::move(*res);
    }
} // namespace ctls