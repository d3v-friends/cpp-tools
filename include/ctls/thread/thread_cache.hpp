#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <utility>

#include "ctls/thread/thread_manager.hpp"
#include "ctls/thread/wait.hpp"

namespace ctls {
    // updater 에러는 예외를 허용하지 않는다. 예외발생시 다른데서 에러가 난다.
    // updater 안에서 thread_cache 의 기능 사용하지 말것. mutex 경합
    template <class RES, class PARAM> class thread_cache {
        using updater = std::function<std::optional<RES>(std::optional<PARAM>)>;

    protected:
        mutable std::mutex _mutex;
        std::mutex _fn_mutex;
        thread_manager& _thread_manager;
        std::chrono::steady_clock::time_point _last_queried_at;
        std::chrono::steady_clock::duration _wait;
        updater _fn;
        std::optional<PARAM> _param;
        std::optional<RES> _value;
        std::uint64_t _thread_id = 0;

    public:
        explicit thread_cache(
            thread_manager& thread_manager,
            updater fn,
            std::optional<PARAM> param,
            const std::chrono::steady_clock::duration wait = std::chrono::seconds(1))
            : _thread_manager(thread_manager),
              _last_queried_at(std::chrono::steady_clock::now()), _wait(wait),
              _fn(std::move(fn)), _param(std::move(param)), _value(_fn(_param)),
              _thread_id(
                  _thread_manager.run([this](const std::stop_token& t) { update(t); })) {}

        virtual ~thread_cache() {
            if (_thread_id != 0) {
                _thread_manager.stop(_thread_id);
            }
        }

        thread_cache(const thread_cache&) = delete;
        thread_cache& operator=(const thread_cache&) = delete;
        thread_cache(thread_cache&&) = delete;
        thread_cache& operator=(thread_cache&&) = delete;

        void set_param(std::optional<PARAM> param) {
            std::unique_lock lock(_mutex);
            _param = std::move(param);
            lock.unlock();
            refresh();
        }

        std::chrono::steady_clock::time_point get_last_queried_at() const {
            std::scoped_lock lock(_mutex);
            return _last_queried_at;
        }

        std::optional<RES> get() const {
            // 값이 바뀔 파라미터를 락건다. fn 작동중이면 예전값으로 나온다.
            std::scoped_lock lock(_mutex);
            return _value;
        }

        void refresh() {
            std::scoped_lock fn_lock(_fn_mutex);

            std::unique_lock lock(_mutex);
            auto param = _param;
            lock.unlock();

            auto value = _fn(param);

            lock.lock();
            _value = std::move(value);
            _last_queried_at = std::chrono::steady_clock::now();
        }

    private:
        void update(const std::stop_token& token) {
            while (wait_thread(token, _wait)) {
                refresh();
            }
        }
    };
} // namespace ctls