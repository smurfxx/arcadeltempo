// Save states: the whole emulated machine (CPU, memory, DOS host, Miles) in a byte buffer.
// The layout is private to this program: a state is only loaded by the same version
// with the same AOT.EX_ (see kStateVersion and the image check in DosHost).
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

const uint32_t kStateVersion = 1;

class StateWriter {
public:
    std::vector<uint8_t> buf;

    void bytes(const void* p, size_t n) {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        buf.insert(buf.end(), b, b + n);
    }
    template <class T>
    void put(const T& v) {
        static_assert(std::is_trivially_copyable<T>::value, "plain data only");
        bytes(&v, sizeof v);
    }
    void str(const std::string& s) {
        put(uint32_t(s.size()));
        bytes(s.data(), s.size());
    }
    template <class T>
    void vec(const std::vector<T>& v) {
        put(uint32_t(v.size()));
        if (!v.empty()) bytes(v.data(), v.size() * sizeof(T));
    }
};

class StateReader {
public:
    StateReader(const uint8_t* p, size_t n) : p_(p), n_(n) {}
    bool ok() const { return ok_; }
    bool atEnd() const { return pos_ == n_; }

    bool bytes(void* dst, size_t n) {
        if (!ok_ || n > n_ - pos_) return ok_ = false;
        std::memcpy(dst, p_ + pos_, n);
        pos_ += n;
        return true;
    }
    template <class T>
    T get() {
        static_assert(std::is_trivially_copyable<T>::value, "plain data only");
        T v{};
        bytes(&v, sizeof v);
        return v;
    }
    template <class T>
    void get(T& v) {
        v = get<T>();
    }
    std::string str() {
        const uint32_t n = get<uint32_t>();
        if (!ok_ || n > n_ - pos_) {
            ok_ = false;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(p_ + pos_), n);
        pos_ += n;
        return s;
    }
    template <class T>
    void vec(std::vector<T>& v) {
        const uint32_t n = get<uint32_t>();
        if (!ok_ || uint64_t(n) * sizeof(T) > n_ - pos_) {
            ok_ = false;
            return;
        }
        v.resize(n);
        if (n) bytes(v.data(), n * sizeof(T));
    }

private:
    const uint8_t* p_;
    size_t n_, pos_ = 0;
    bool ok_ = true;
};
