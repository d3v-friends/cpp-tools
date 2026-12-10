#pragma once
#include <atomic>
#include <concepts>
#include <functional>
#include <mutex>
#include <utility>

#include "call_once.hpp"

namespace ctls {
    template <class F>
    concept once_void_fn = std::invocable<F> && std::is_void_v<std::invoke_result_t<F>>;

    class fn_once {
        std::atomic_bool _is_run;
        std::once_flag _flag;

    public:
        explicit fn_once() : _is_run(false) {}
        ~fn_once() = default;
        fn_once(const fn_once&) = delete;
        fn_once operator=(const fn_once&) = delete;
        fn_once(fn_once&&) = delete;
        fn_once& operator=(fn_once&&) = delete;

        bool is_run() const noexcept {
            return _is_run.load(std::memory_order_acquire);
        }

        template <once_void_fn F> void call(F&& fn) {
            std::call_once(_flag, [this, &fn] {
                std::invoke(std::forward<F>(fn));
                _is_run.store(true, std::memory_order_release);
            });
        }

        template <once_fn F> result<> call(F&& fn) {
            // 멤버 안에서는 ctls:: 를 붙임 (멤버 이름에 가려지지 않게)
            return ctls::call_once(_flag, [this, &fn]() -> result<> {
                result<> res = std::invoke(std::forward<F>(fn));
                _is_run.store(true, std::memory_order_release);
                return res;
            });
        }

        template <once_result_fn F>
        std::remove_cvref_t<std::invoke_result_t<F>> call_with_result(F&& fn) {
            using R = std::remove_cvref_t<std::invoke_result_t<F>>;
            return ctls::call_once_with_result(_flag, [this, &fn]() -> R {
                R res = std::invoke(std::forward<F>(fn));
                _is_run.store(true, std::memory_order_release);
                return res;
            });
        }
    };
} // namespace ctls