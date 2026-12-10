#pragma once
#include <atomic>
#include <concepts>
#include <functional>
#include <mutex>
#include <type_traits>
#include <utility>

#include "call_once.hpp"
#include "ctls/error/result.hpp"

namespace ctls {
    template <class F>
    concept once_void_fn = std::invocable<F> && std::is_void_v<std::invoke_result_t<F>>;

    template <class F>
    using once_return_t = std::
        conditional_t<once_fn<F>, result<>, std::remove_cvref_t<std::invoke_result_t<F>>>;

    class fn_once {
        std::atomic_bool _is_called;
        std::once_flag _flag;

    public:
        explicit fn_once() : _is_called(false) {}
        ~fn_once() = default;
        fn_once(const fn_once&) = delete;
        fn_once operator=(const fn_once&) = delete;
        fn_once(fn_once&&) = delete;
        fn_once& operator=(fn_once&&) = delete;

        bool is_called() const noexcept {
            return _is_called.load(std::memory_order_acquire);
        }

        template <class F>
            requires once_fn<F> || once_result_fn<F>
        once_return_t<F> call_once(F&& fn) {
            once_return_t<F> res = failed("already called");
            std::call_once(_flag, [this, &res, &fn] {
                res = std::invoke(std::forward<F>(fn));
                _is_called.store(true, std::memory_order_release);
            });
            return res;
        }
    };
} // namespace ctls