#pragma once
#include <map>
#include <any>
#include <typeindex>
#include <stdexcept>
#include <functional>
#include <utility>
#include <initializer_list>
#include <iterator>
#include <typeinfo>

//
// FunctionMap - 一个类型擦除的函数表（行为类似 std::map 的基础访问接口）
// 每个 key 可以存放任意签名的可调用对象（返回类型和参数列表互不影响）
// 插入/访问时需显式指定签名 R(Args...) 以保证类型安全。
// 修改点：将 mapped_type 改为可默认构造的 Entry，避免 operator[] 导致的类型索引无默认构造错误。
//

template<typename T>
struct function_traits; // 前向声明

// 函数指针
template<typename R, typename... Args>
struct function_traits<R(*)(Args...)> {
    using return_type = R;
    using args_tuple = std::tuple<Args...>;
    static constexpr std::size_t arity = sizeof...(Args);
};

// std::function
template<typename R, typename... Args>
struct function_traits<std::function<R(Args...)>> {
    using return_type = R;
    using args_tuple = std::tuple<Args...>;
    static constexpr std::size_t arity = sizeof...(Args);
};

// 成员函数指针（const 与 非 const）
template<typename C, typename R, typename... Args>
struct function_traits<R(C::*)(Args...) const> {
    using return_type = R;
    using args_tuple = std::tuple<Args...>;
    static constexpr std::size_t arity = sizeof...(Args);
};

template<typename C, typename R, typename... Args>
struct function_traits<R(C::*)(Args...)> {
    using return_type = R;
    using args_tuple = std::tuple<Args...>;
    static constexpr std::size_t arity = sizeof...(Args);
};

// 可调用对象（例如 lambda）：退化为其 operator()
template<typename T>
struct function_traits : function_traits<decltype(&std::decay_t<T>::operator())> {};


template<typename Key, typename Compare = std::less<Key>>
class FunctionMap
{
public:
    using key_type = Key;
    using size_type = std::size_t;

private:
    struct Entry {
        std::type_index type;
        std::any any;
        Entry() : type(typeid(void)), any() {}
        Entry(std::type_index t, std::any a) : type(t), any(std::move(a)) {}
    };

    std::map<key_type, Entry, Compare> map_;

public:
    using GenericInvoker = std::function<std::any(const std::vector<std::any>&)>;

    FunctionMap() = default;

    // initializer-list construction convenience
    template<typename R, typename... Args>
    FunctionMap(std::initializer_list<std::pair<const key_type, std::function<R(Args...)>>> init)
    {
        for (auto &p : init) {
            insert_or_assign<R, Args...>(p.first, p.second);
        }
    }

    // basic map-like queries
    bool empty() const noexcept { return map_.empty(); }
    size_type size() const noexcept { return map_.size(); }
    void clear() noexcept { map_.clear(); }

    bool contains(const key_type& k) const noexcept {
        return map_.find(k) != map_.end();
    }

    // erase by key; returns number of elements erased (0 or 1)
    size_type erase(const key_type& k) noexcept {
        return map_.erase(k);
    }

    // Insert or assign a callable with explicit signature R(Args...)
    // The callable F must be convertible to std::function<R(Args...)>
    template<typename R, typename... Args, typename F>
    void insert_or_assign(const key_type& k, F&& f) {
        using Fn = std::function<R(Args...)>;
        Entry e{ std::type_index(typeid(Fn)), std::any(Fn(std::forward<F>(f))) };
        map_.insert_or_assign(k, std::move(e));
    }

    // Convenience overload taking an std::function directly
    template<typename R, typename... Args>
    void insert_or_assign(const key_type& k, const std::function<R(Args...)>& f) {
        using Fn = std::function<R(Args...)>;
        Entry e{ std::type_index(typeid(Fn)), std::any(f) };
        map_.insert_or_assign(k, std::move(e));
    }

    // Access stored function by key with expected signature R(Args...)
    // Throws std::out_of_range if key not found, std::bad_any_cast on cast failure,
    // or std::runtime_error if stored signature != requested signature.
    template<typename R, typename... Args>
    std::function<R(Args...)> at(const key_type& k) const {
        auto it = map_.find(k);
        if (it == map_.end()) throw std::out_of_range("FunctionMap::at - key not found");
        std::type_index reqType = std::type_index(typeid(std::function<R(Args...)>));
        if (it->second.type != reqType) throw std::runtime_error("FunctionMap::at - signature mismatch");
        return std::any_cast<std::function<R(Args...)>>(it->second.any);
    }

    // Get reference to stored std::function for in-place modification.
    // Throws on missing key or signature mismatch.
    template<typename R, typename... Args>
    std::function<R(Args...)>& at_ref(const key_type& k) {
        auto it = map_.find(k);
        if (it == map_.end()) throw std::out_of_range("FunctionMap::at_ref - key not found");
        std::type_index reqType = std::type_index(typeid(std::function<R(Args...)>));
        if (it->second.type != reqType) throw std::runtime_error("FunctionMap::at_ref - signature mismatch");
        return std::any_cast<std::function<R(Args...)>&>(it->second.any);
    }

    // Invoke stored callable directly with given signature
    // Throws on missing key or signature mismatch.
    template<typename R, typename... Args>
    R invoke(const key_type& k, Args&&... args) const {
        std::function<R(Args...)> f = at<R, Args...>(k); // copy
        return f(std::forward<Args>(args)...);
    }

    // find: returns pointer-like access; returns nullptr if not found or signature mismatch
    template<typename R, typename... Args>
    std::function<R(Args...)>* find(const key_type& k) {
        auto it = map_.find(k);
        if (it == map_.end()) return nullptr;
        std::type_index reqType = std::type_index(typeid(std::function<R(Args...)>));
        if (it->second.type != reqType) return nullptr;
        return std::any_cast<std::function<R(Args...)>>(&it->second.any);
    }

    template<typename R, typename... Args>
    const std::function<R(Args...)>* find(const key_type& k) const {
        auto it = map_.find(k);
        if (it == map_.end()) return nullptr;
        std::type_index reqType = std::type_index(typeid(std::function<R(Args...)>));
        if (it->second.type != reqType) return nullptr;
        return std::any_cast<std::function<R(Args...)>>(&it->second.any);
    }

    // Iteration helpers exposing underlying keys (read-only)
    struct const_key_iterator {
        using base_it_t = typename std::map<key_type, Entry, Compare>::const_iterator;
        base_it_t it_;
        const_key_iterator(base_it_t it) : it_(it) {}
        const key_type& operator*() const { return it_->first; }
        const_key_iterator& operator++() { ++it_; return *this; }
        bool operator!=(const const_key_iterator& o) const { return it_ != o.it_; }
    };

    const_key_iterator keys_begin() const { return const_key_iterator(map_.cbegin()); }
    const_key_iterator keys_end() const { return const_key_iterator(map_.cend()); }

    template<typename F>
    void insert_generic(const key_type& k, F&& f) {
        GenericInvoker inv = make_any_invoker(std::forward<F>(f));
        Entry e{ std::type_index(typeid(GenericInvoker)), std::any(std::move(inv)) };
        map_.insert_or_assign(k, std::move(e));
    }

    // 获取 GenericInvoker（抛出异常如果 key 不存在或不是 GenericInvoker）
    GenericInvoker at_generic(const key_type& k) const {
        auto it = map_.find(k);
        if (it == map_.end()) throw std::out_of_range("FunctionMap::at_generic - key not found");
        if (it->second.type != std::type_index(typeid(GenericInvoker)))
            throw std::runtime_error("FunctionMap::at_generic - stored not a GenericInvoker");
        return std::any_cast<GenericInvoker>(it->second.any);
    }

    // find_generic 返回指针或 nullptr（不抛异常）
    const GenericInvoker* find_generic(const key_type& k) const {
        auto it = map_.find(k);
        if (it == map_.end()) return nullptr;
        if (it->second.type != std::type_index(typeid(GenericInvoker))) return nullptr;
        return std::any_cast<GenericInvoker>(&it->second.any);
    }
private:
    // 调用辅助：把 std::vector<std::any> 转换成具体参数并调用
    template<typename F, typename R, typename... Args>
    static std::any invoke_any_impl(F& func, const std::vector<std::any>& args, std::index_sequence_for<Args...>) {
        if (args.size() != sizeof...(Args)) throw std::runtime_error("FunctionMap: argument count mismatch");
        // 使用 std::any_cast 转换参数（可能抛 std::bad_any_cast）
        if constexpr (std::is_void_v<R>) {
            func(std::any_cast<std::decay_t<Args>>(args[std::integral_constant<std::size_t, 0>::value])...); // dummy to satisfy syntax error branch removed below
            // 上面行用于占位，在后续展开时不会直接被使用；改用下面的方式展开正确的调用：
        }
        // 为了正确展开参数列表，使用下列技巧：
        return invoke_any_impl_expand<F, R, Args...>(func, args, std::index_sequence_for<Args...>{});
    }

    template<typename F, typename R, typename... Args>
    static std::any invoke_any_impl_expand(F& func, const std::vector<std::any>& args, std::index_sequence_for<Args...>) {
        // 实际展开并调用
        if constexpr (std::is_void_v<R>) {
            // 调用并返回空 any
            (void)std::initializer_list<int>{ ((void)std::any_cast<std::decay_t<Args>>(args[(size_t)std::integral_constant<std::size_t, (size_t)0>::value]), 0)... }; // 占位避免警告（不影响展开）
            // 正确展开调用（利用折叠展开索引）
            call_void_with_any_args<F, Args...>(func, args, std::index_sequence_for<Args...>{});
            return std::any();
        }
        else {
            auto res = call_with_any_args<F, R, Args...>(func, args, std::index_sequence_for<Args...>{});
            return std::any(std::move(res));
        }
    }

    // helper：用索引展开并调用（返回具体类型）
    template<typename F, typename R, typename... Args, std::size_t... Is>
    static R call_with_any_args(F& func, const std::vector<std::any>& args, std::index_sequence<Is...>) {
        return func(std::any_cast<std::decay_t<Args>>(args[Is])...);
    }

    // helper：void 返回版本
    template<typename F, typename... Args, std::size_t... Is>
    static void call_void_with_any_args(F& func, const std::vector<std::any>& args, std::index_sequence<Is...>) {
        func(std::any_cast<std::decay_t<Args>>(args[Is])...);
    }

    // 从可调用对象构建 GenericInvoker（主入口）
    template<typename F>
    static GenericInvoker make_any_invoker(F&& f) {
        using DecayF = std::decay_t<F>;
        using traits = function_traits<DecayF>;
        using args_tuple = typename traits::args_tuple;
        // delegate 到 专门化 impl 来展开 Args...
        return make_any_invoker_impl<DecayF>(std::forward<F>(f), (args_tuple*)nullptr);
    }

    // impl：使用 tuple 类型指针来触发 Args... 展开
    template<typename DecayF, typename... Args>
    static GenericInvoker make_any_invoker_impl(DecayF&& f, std::tuple<Args...>*) {
        using R = typename function_traits<DecayF>::return_type;
        // capture by value/move
        return [func = std::forward<DecayF>(f)](const std::vector<std::any>& args) -> std::any {
            return invoke_any_impl<decltype(func), R, Args...>(const_cast<decltype(func)&>(func), args, std::index_sequence_for<Args...>{});
            };
    }
};

