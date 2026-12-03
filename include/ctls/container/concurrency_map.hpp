#pragma once

#include <concepts>
#include <map>
#include <mutex>
#include <tuple>
#include <utility>

#include "ctls/error/result.hpp"

namespace ctls {
    template <typename K, typename V> class concurrency_map {
    public:
        explicit concurrency_map() = default;
        concurrency_map(const concurrency_map&) = delete;
        concurrency_map& operator=(const concurrency_map&) = delete;
        concurrency_map(concurrency_map&&) = delete;
        concurrency_map& operator=(concurrency_map&&) = delete;

        // 락이 안걸리므로 주의 하기
        std::map<K, V>& raw() {
            return _map;
        }

        // 키 값만 복사
        std::vector<K> keys() const
            requires std::copy_constructible<K>
        {
            std::scoped_lock lock{_mutex};
            std::vector<K> res;
            res.reserve(_map.size());
            for (const auto& [key, value] : _map) {
                res.push_back(key);
            }
            return res;
        }

        // 목록으로 출력
        std::vector<std::pair<K, V>> entries() const
            requires std::copy_constructible<K> && std::copy_constructible<V>
        {
            std::scoped_lock lock{_mutex};
            return {_map.begin(), _map.end()};
        }

        template <typename... ARGS> result<> try_emplace(K key, ARGS&&... args) {
            std::scoped_lock lock{_mutex};
            auto [it, inserted] =
                _map.try_emplace(std::move(key), std::forward<ARGS>(args)...);
            if (!inserted) {
                return failed("key already exists");
            }
            return ok;
        }

        template <typename... ARGS> result<> emplace(K key, ARGS&&... args) {
            std::scoped_lock lock{_mutex};
            auto [it, inserted] = _map.emplace(
                std::piecewise_construct, std::forward_as_tuple(std::move(key)),
                std::forward_as_tuple(std::forward<ARGS>(args)...));
            if (!inserted) {
                return failed("key already exists");
            }
            return ok;
        }

        // 복사해서 반환
        result<V> get(const K& key) const
            requires std::copy_constructible<V>
        {
            std::scoped_lock lock{_mutex};
            auto it = _map.find(key);
            if (it == _map.end()) {
                return failed("key not found");
            }
            return it->second; // 락이 걸린 상태에서 복사해서 반환
        }

        // 비우기
        void clear() {
            std::scoped_lock lock{_mutex};
            _map.clear();
        }

    private:
        mutable std::mutex _mutex;
        std::map<K, V> _map;
    };
} // namespace ctls