#pragma once

#include <chrono>
#include <functional>
#include <optional>
#include <utility>

#include "ctls/thread/thread_manager.hpp"
#include "thread_cache.hpp"

namespace ctls {
    template <class RES>
    class thread_cache_non_param : public thread_cache<RES, int> {
        using updater = std::function<std::optional<RES>()>;

    public:
        explicit thread_cache_non_param(
            thread_manager& thread_manager,
            updater&& fn,
            const std::chrono::steady_clock::duration wait = std::chrono::seconds(1))
            : thread_cache<RES, int>(
                  thread_manager,
                  [fn = std::move(fn)](auto) -> std::optional<RES> { return fn(); },
                  std::nullopt,
                  wait) {}
        thread_cache_non_param(const thread_cache_non_param&) = delete;
        thread_cache_non_param& operator=(const thread_cache_non_param&) = delete;
        thread_cache_non_param(thread_cache_non_param&&) = delete;
        thread_cache_non_param& operator=(thread_cache_non_param&&) = delete;
        ~thread_cache_non_param() override = default;

    private:
        using thread_cache<RES, int>::set_param;
    };

} // namespace ctls